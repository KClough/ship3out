/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "wall_response.h"
#include "effects.h"
#include "motion_step.h"
#include "race_selection.h"
#include "ship_geometry.h"
#include "track_geometry.h"
#include <math.h>

/* Velocity is in 1/64 race units per PAL update, normals in 1/4096.
 * A shallow retail side kick can stop 64 units of inward travel. */
enum { SIDE_KICK = 64 * 64 * 4096, FAST_IMPACT = 2 * SIDE_KICK };

/* A side probe can touch a substep before the nose. Check whether the
 * incoming motion would take the nose through this face in one PAL update,
 * before the soft response removes the velocity into it. Test the crossing,
 * not the end of the path, which may already be beyond the face's edge. */
static bool nose_crosses_wall(const Circuit *circuit, const TrackFace *face, VECTOR point,
                              VECTOR nose, int32_t distance, VECTOR velocity, Gte *gte)
{
    /* Don't turn a glancing touch into a hit if retail's shallow side
     * kick could already stop the closing motion. */
    const int32_t x = face->normal.vx, y = face->normal.vy, z = face->normal.vz;
    if (((int64_t)velocity.vx + x) * x + ((int64_t)velocity.vy + (y >> 1)) * y +
        ((int64_t)velocity.vz + z) * z >= 0)
        return false;
    const VECTOR drift = {velocity.vx / 64, velocity.vy / 64, velocity.vz / 64, 0};
    const VECTOR end = {(int32_t)((uint32_t)nose.vx + (uint32_t)drift.vx),
                        (int32_t)((uint32_t)nose.vy + (uint32_t)drift.vy),
                        (int32_t)((uint32_t)nose.vz + (uint32_t)drift.vz), 0};
    const int32_t future = ship_effect_plane_distance(gte, point, end, face->normal);
    if (future >= 0) return false;
    const double t = (double)distance / ((double)distance - future);
    const VECTOR crossing = {(int32_t)((uint32_t)nose.vx + (uint32_t)lround(t * drift.vx)),
                             (int32_t)((uint32_t)nose.vy + (uint32_t)lround(t * drift.vy)),
                             (int32_t)((uint32_t)nose.vz + (uint32_t)lround(t * drift.vz)), 0};
    return ship_face_contains(circuit, face, crossing, 0, 1, gte) == 1;
}

/* Keep earlier faces on cooldown across a seam (A -> B -> A). Section
 * face offsets and counts are signed 16-bit, so their sum fits uint16_t. */
static void record_impact(ShipWallImpact *last, const TrackFace *face, bool nose, const ShipWallContact *in)
{
    const int64_t elapsed = in->now - last->time;
    unsigned count = 0;
    if (in->response.substepped && last->face && elapsed < SHIP_MOTION_UNITS) {
        for (unsigned i = 0; i < last->count; ++i) {
            const int64_t age = last->prior[i].age + elapsed;
            if (age < SHIP_MOTION_UNITS) {
                last->prior[count].face = last->prior[i].face;
                last->prior[count++].age = (uint16_t)age;
            }
        }
        last->prior[count].face = (uint16_t)(last->face - in->circuit->faces);
        last->prior[count++].age = (uint16_t)elapsed;
    }
    last->count = (uint8_t)count;
    last->face = face;
    last->time = in->now;
    last->nose = last->touching = nose;
    last->blocked = 0;
}

/* Classify a slide at PAL cadence without letting the visible hull follow
 * the blocked trajectory. Only current, physical probes can move the ship. */
static void separate(Ship *ship, VECTOR point, VECTOR probe, Normal normal, VECTOR *travel)
{
    const double x = normal.vx, y = normal.vy, z = normal.vz;
    const double outward = x * ((double)point.vx - probe.vx) +
                           y * ((double)point.vy - probe.vy) +
                           z * ((double)point.vz - probe.vz);
    const double scale = (outward + 4096) / (x * x + y * y + z * z);
    const int32_t dx = lround(x * scale), dy = lround(y * scale), dz = lround(z * scale);
    ship->pos.vx = (int32_t)((uint32_t)ship->pos.vx + (uint32_t)dx);
    ship->pos.vy = (int32_t)((uint32_t)ship->pos.vy + (uint32_t)dy);
    ship->pos.vz = (int32_t)((uint32_t)ship->pos.vz + (uint32_t)dz);
    if (travel) {
        travel->vx = (int32_t)((uint32_t)travel->vx + (uint32_t)dx);
        travel->vy = (int32_t)((uint32_t)travel->vy + (uint32_t)dy);
        travel->vz = (int32_t)((uint32_t)travel->vz + (uint32_t)dz);
    }
}

int32_t ship_wall_contact(Ship *ship, const VECTOR probe[4], const Section *section, int32_t mode,
                          const ShipWallContact *in)
{
    ShipWallImpact *last = in->impacts ? &in->impacts[ship->ship_index] : NULL;
    const bool subdivided = in->response.substepped && last;
    const bool carried = subdivided && (last->separation.vx || last->separation.vy || last->separation.vz);
    const VECTOR *real = probe;
    VECTOR projected[4];
    VECTOR offset = {0};
    if (carried) {
        /* Consume the old displacement. Only actual contact below can
         * carry it forward, including when the section has no wall. */
        offset = last->separation;
        last->separation = (VECTOR){0};
        for (unsigned i = 0; i < 4; ++i)
            projected[i] = (VECTOR){(int32_t)((uint32_t)probe[i].vx - (uint32_t)offset.vx),
                                    (int32_t)((uint32_t)probe[i].vy - (uint32_t)offset.vy),
                                    (int32_t)((uint32_t)probe[i].vz - (uint32_t)offset.vz), 0};
        probe = projected;
    }
    const Circuit *circuit = in->circuit;
    const TrackFace *face = &circuit->faces[section->face];
    int16_t count = 0;
    while (!(face->flags & 1)) {
        ++face;
        count = (int16_t)(count + 1);
    }
    const TrackPoint *p0 = &circuit->points[face->point[0]];
    if (in->response.damage->race_flags->height_gate &&
        (int32_t)((uint32_t)p0->vy - (uint32_t)probe[0].vy) >= 0x5dd) {
        return -1;
    }
    const TrackPoint *p1 = &circuit->points[face->point[1]];
    const TrackPoint *p3 = &circuit->points[face->point[3]];
    uint32_t along = ((uint32_t)p0->vx - (uint32_t)p1->vx) * (uint32_t)ship->dir[0] +
                     ((uint32_t)p0->vy - (uint32_t)p1->vy) * (uint32_t)ship->dir[1] +
                     ((uint32_t)p0->vz - (uint32_t)p1->vz) * (uint32_t)ship->dir[2];
    const uint32_t towards =
        ((uint32_t)section->pos[0] - (uint32_t)probe[0].vx) * ((uint32_t)p0->vx - (uint32_t)p3->vx) +
        ((uint32_t)section->pos[1] - (uint32_t)probe[0].vy) * ((uint32_t)p0->vy - (uint32_t)p3->vy) +
        ((uint32_t)section->pos[2] - (uint32_t)probe[0].vz) * ((uint32_t)p0->vz - (uint32_t)p3->vz);
    int16_t start = 0;
    if (ship_track_alternate(in->track) && section->face_count >= 5) {
        count = section->face_count;
        if ((int32_t)towards > 0)
            along = 0u - along;
    } else if ((int32_t)towards > 0) {
        along = 0u - along;
    } else {
        start = (int16_t)(count + 2);
        count = section->face_count;
    }
    count = (int16_t)(count - start);
    int32_t result = count ? 0 : -1;
    if (section->face_count >= 7) {
        start = 0;
        count = section->face_count;
    }
    if (result)
        return result;
    Racer *racers = in->response.damage->racers;
    face = &circuit->faces[section->face] + start;
    bool scraped = false;
    while (count > 0) {
        while (face->flags & 1) {
            count = (int16_t)(count - 1);
            ++face;
        }
        const TrackPoint *corner = &circuit->points[face->point[0]];
        /* A fresh, fast impact needs the immediate substep response. Keep
         * the per-face cooldown independent of the sampling clock. */
        const bool same = subdivided && last->face == face;
        bool repeat = false;
        if (subdivided && in->now - last->time < SHIP_MOTION_UNITS) {
            repeat = same;
            for (unsigned i = 0; !repeat && i < last->count; ++i)
                repeat = face == circuit->faces + last->prior[i].face &&
                         in->now - last->time + last->prior[i].age < SHIP_MOTION_UNITS;
        }
        const VECTOR point = {corner->vx, corner->vy, corner->vz, 0};
        const Normal n = face->normal;
        const int64_t inward = subdivided ? -((int64_t)n.vx * ship->vel.vx + (int64_t)n.vy * ship->vel.vy +
                                              (int64_t)n.vz * ship->vel.vz) : 0;
        const bool sampled = subdivided && (carried || inward <= FAST_IMPACT);
        if (sampled && in->now % SHIP_MOTION_UNITS) repeat = true;
        const int32_t real_nose = ship_effect_plane_distance(in->gte, point, real[1], n);
        int32_t deepest = 0;
        unsigned deepest_probe = 1;
        if (carried) {
            /* No retained pressure across a gap. A projected probe alone
             * must never cause a response or a positional correction. */
            int32_t nearest = real_nose;
            if (mode != 1 && nearest <= 0 && ship_face_contains(circuit, face, real[1], nearest, 1, in->gte) != 1)
                nearest = 1;
            for (unsigned i = 2; i < 4; ++i) {
                const int32_t d = ship_effect_plane_distance(in->gte, point, real[i], n);
                if (d <= 0 && d < nearest && ship_face_contains(circuit, face, real[i], d, 1, in->gte) == 1) {
                    nearest = d;
                    deepest_probe = i;
                }
            }
            if (nearest > 0) {
                ++face;
                count = (int16_t)(count - 1);
                continue;
            }
            /* At a seam the projected side may briefly miss the polygon
             * while the hull still touches it. Don't lose that travel
             * between samples; a miss on the PAL tick ends the slide. */
            if (in->now % SHIP_MOTION_UNITS) last->separation = offset;
            deepest = nearest;
        }
        const int32_t nose_distance = carried ? ship_effect_plane_distance(in->gte, point, probe[1], n) : real_nose;
        /* During an established slide, don't promote a side touch to
         * damage if the real nose is clear and a side kick can stop it. */
        const bool glancing = sampled && real_nose > 0 && inward <= SIDE_KICK && last->face && !last->nose &&
                              in->now - last->time <= 2 * SHIP_MOTION_UNITS;
        if (!glancing && nose_distance <= 0 &&
            (mode == 1 || ship_face_contains(circuit, face, probe[1], nose_distance, 1, in->gte) == 1)) {
            /* Continuous contact: the extra probes already stopped part
             * of this interval's inward travel. Count it toward the next
             * scrape's strength, never toward the separation distance. */
            if (repeat) {
                if (same && last->nose) {
                    last->touching = true;
                    const int64_t blocked = last->blocked - (int64_t)nose_distance;
                    last->blocked = blocked > SHIP_WALL_SCRAPE_LIMIT ? SHIP_WALL_SCRAPE_LIMIT : (int16_t)blocked;
                }
            } else {
                int32_t distance = nose_distance;
                if (!sampled && same && in->now - last->time == SHIP_MOTION_UNITS && distance > -SHIP_WALL_SCRAPE_LIMIT)
                    distance -= last->blocked;
                ship_wall_scrape(ship, face, corner, (int32_t)along, distance, &in->response);
            }
            scraped = true;
            result = 1;
            if (!carried) deepest = nose_distance;
        }
        for (unsigned i = 2; i < 4; ++i) {
            const int32_t distance = ship_effect_plane_distance(in->gte, point, probe[i], face->normal);
            if (distance > 0)
                continue;
            if (ship_face_contains(circuit, face, probe[i], distance, 1, in->gte) != 1)
                continue;
            result = 1;
            if (!carried && distance < deepest) {
                deepest = distance;
                deepest_probe = i;
            }
            if (!repeat) {
                if (!sampled && in->response.substepped && !scraped && !(section->flags & 0xc) && nose_distance > 0 &&
                    nose_crosses_wall(circuit, face, point, probe[1], nose_distance, ship->vel, in->gte)) {
                    /* Classify the impact, but use actual penetration for both
                     * its response strength and positional correction. */
                    ship_wall_scrape(ship, face, corner, (int32_t)along, distance, &in->response);
                    scraped = true;
                }
                if (scraped && !(section->flags & 0xc))
                    ship_wall_hit(ship, face, (int32_t)along, distance, probe[i], &in->response);
                else {
                    /* Use the retail side impulse, but not its extra
                     * full-tick movement on deep contacts. */
                    const VECTOR at = ship->pos;
                    ship_wall_soft(ship, face, distance, racers, in->selected, in->levels,
                                   in->response.substepped && !sampled);
                    if (sampled) ship->pos = at;
                }
            }
        }
        if (result == 1) {
            VECTOR *travel = sampled && (repeat || !scraped) ? &last->separation : NULL;
            if (sampled) last->separation = travel ? offset : (VECTOR){0};
            if (in->response.substepped && deepest < 0)
                separate(ship, point, real[deepest_probe], n, travel);
            if (last && !repeat)
                record_impact(last, face, scraped, in);
            break;
        }
        ++face;
        count = (int16_t)(count - 1);
    }
    return result;
}
