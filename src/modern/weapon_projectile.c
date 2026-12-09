/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "weapon_dispatch.h"
#include "ship_abort.h"
#include "weapon_projectile.h"
#include "camera_simulation.h"
#include "collision_vectors.h"
#include "effects.h"
#include "gte_math.h"
#include "racer_effects.h"
#include "sound_geometry.h"
#include "track_geometry.h"

static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t sub(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }
static int32_t mul(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }

static const TrackFace *face_at(const Circuit *circuit, int32_t index)
{
    if (index < 0 || index >= circuit->face_count) abort();
    return &circuit->faces[index];
}

/* Retail scans forward without a bound; shipped sections reach a flagged
 * face inside the circuit. */
static const TrackFace *flagged_face(const Circuit *circuit, int32_t index)
{
    while (!(face_at(circuit, index)->flags & 1)) ++index;
    return &circuit->faces[index];
}

static const TrackPoint *first_point(const Circuit *circuit, const TrackFace *face)
{
    if (face->point[0] < 0 || face->point[0] >= circuit->point_count) abort();
    return &circuit->points[face->point[0]];
}

static Ship *owner_ship(const CallbackRecord *record, const ShipDamage *damage)
{
    if (record->ship_index >= 15) abort();
    return &damage->ships[record->ship_index];
}

/* Height of (x, z) projected onto the x/z run from a to b, scaled by the
 * rise: ((dot / length) << 16) / length * rise >> 16, all in words. */
static int32_t ride(const TrackPoint *a, const TrackPoint *b, int32_t x, int32_t z, Gte *gte)
{
    const int32_t dx = sub(b->vx, a->vx), dz = sub(b->vz, a->vz);
    const int32_t length = (int32_t)ship_square_root0(gte, add(mul(dx, dx), mul(dz, dz)));
    if (length == 0) abort();
    int32_t projection = add(mul(dx, sub(x, a->vx)), mul(dz, sub(z, a->vz))) / length;
    projection = (int32_t)((uint32_t)projection << 16) / length;
    return mul(sub(b->vy, a->vy), projection) >> 16;
}

static void play(const ShipProjectile *in, int16_t sample, VECTOR position, int16_t gain)
{
    const ShipDamage *damage = in->damage;
    ship_sound_position_play(damage->sound, damage->spatial, sample, 0, position, in->first, gain);
    if (in->second)
        ship_sound_position_play(damage->sound, damage->spatial, sample, 0, position, in->second, gain);
}

void ship_weapon_projectile_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipProjectile *in = weapons->projectile;
    const ShipDamage *damage = in->damage;
    const Circuit *circuit = in->circuit;
    /* Phased, the countdown lands at the last phase; earlier phases read its
     * share so far. */
    const ShipMotionStep step = weapons->step;
    int32_t life;
    if (step.count <= 1 || step.phase + 1 == step.count) {
        record->active = (int16_t)sub(record->active, in->speed_scale);
        life = record->active;
    } else {
        life = sub(record->active, mul(in->speed_scale, (int32_t)step.phase + 1) / (int32_t)step.count);
    }
    const int32_t hold = mul(in->start, 5);
    if (life > hold) {
        const Ship *owner = owner_ship(record, damage);
        if (ship_racer_type_zero(damage->racers, record->ship_index)) {
            const int32_t n = (int32_t)((uint32_t)sub(life, hold) << 8);
            const int32_t d = mul(sub(in->length, in->start), 5);
            if (d == 0 || (d == -1 && n == INT32_MIN)) abort();
            const int32_t factor = n / d;
            record->x = sub(add(owner->pos.vx, owner->dir[0] >> 4), mul(owner->up_axis[0], factor) >> 12);
            record->y = sub(add(owner->pos.vy, owner->dir[1] >> 4), mul(owner->up_axis[1], factor) >> 12);
            record->z = sub(add(owner->pos.vz, owner->dir[2] >> 4), mul(owner->up_axis[2], factor) >> 12);
            return;
        }
    }
    if (!record->kind_data[0]) {
        record->kind_data[0] = 1;
        const Ship *owner = owner_ship(record, damage);
        record->section = owner->section;
        const TrackFace *face = flagged_face(circuit, owner->section->face);
        const VECTOR direction = {owner->dir[0], owner->dir[1], owner->dir[2], 0};
        ship_weapon_plane_projection(record->dir, direction, circuit, face, owner->pos, in->gte);
        const int32_t scale = mul(in->speed_scale, 77);
        const unsigned shift = (uint32_t)add(in->physics_shift, 6) & 31u;
        for (unsigned k = 0; k < 3; ++k)
            record->dir[k] = mul(record->dir[k], scale) >> shift;
        record->vel_x = owner->vel.vx >> 6;
        record->vel_y = owner->vel.vy >> 6;
        record->vel_z = owner->vel.vz >> 6;
        record->floor_distance_or_wave_steps = 0;
        record->x = owner->pos.vx;
        record->y = owner->pos.vy;
        record->z = owner->pos.vz;
    }

    record->section = ship_effect_walk_section(record->section,
        (VECTOR){record->x, record->y, record->z, 0}, damage->walk_mode);
    const Section *section = record->section;
    if (!section->next) abort();
    const TrackFace *face = flagged_face(circuit, section->face);
    const TrackFace *next_face = flagged_face(circuit, section->next->face);
    const int32_t dx = ship_weapon_flight(step, &record->vel_x, record->dir[0], 5);
    ship_weapon_flight(step, &record->vel_y, record->dir[1], 5);
    const int32_t dz = ship_weapon_flight(step, &record->vel_z, record->dir[2], 5);
    record->x = add(record->x, dx);
    record->z = add(record->z, dz);

    const TrackPoint *start = first_point(circuit, face);
    record->y = sub(add(start->vy, ride(start, first_point(circuit, next_face), record->x, record->z, in->gte)), 300);
    const TrackPoint *edge = first_point(circuit, face_at(circuit, (int32_t)(face - circuit->faces) + 1));
    const int32_t rise = sub(edge->vy, start->vy);
    const int32_t across = ride(start, edge, record->x, record->z, in->gte);
    record->angle_y = 0;
    record->y = add(record->y, sub(across, rise >> 1));
    if (life <= 0) *in->type8 = 0;

    const VECTOR position = {record->x, record->y, record->z, 0};
    for (int32_t i = 0; i < 15; ++i) {
        Ship *ship = &damage->ships[i];
        if ((ship->flags_ec & 0x8000) || i == record->ship_index) continue;
        const VECTOR distance = {sub(ship->pos.vx, record->x) >> 2, sub(ship->pos.vy, record->y) >> 2,
                                 sub(ship->pos.vz, record->z) >> 2, 0};
        if (ship_vector_magnitude(distance, in->gte) >= 300) continue;
        if (!(ship->flags & 0x4000) && !(ship->flags_ec & 0x10000)) {
            int32_t factor;
            if (!ship_racer_type_zero(damage->racers, i)) {
                ship->speed >>= 5;
                ship->rate[2] = (int16_t)add(ship->rate[2], ship_random_peek(in->random_a, in->random_b) % 250);
                factor = sub(ship_random_offset_peek(in->random_a, in->random_b), 0x4000);
            } else {
                ship->vel.vx = sub(ship->vel.vx, mul(ship->vel.vx, 3) >> 2);
                ship->vel.vy = sub(ship->vel.vy, mul(ship->vel.vy, 3) >> 2);
                ship->vel.vz = sub(ship->vel.vz, mul(ship->vel.vz, 3) >> 2);
                ship->rate[2] = (int16_t)add(ship->rate[2], ship_random_wide_peek(in->random_a, in->random_b) % 250);
                factor = sub(ship_random_peek(in->random_a, in->random_b), 0x4000);
            }
            ship->yaw_bias = (int16_t)(factor >> 1);
        }
        ship_damage(damage, 13, i, 0);
        if (damage->energies[i] == 100)
            ship_kill_credit(damage->racers, damage->wrecks, damage->racer_count, i, record->ship_index,
                             damage->phase, in->scores, in->tallies, in->league);
        int16_t sample = 1, gain = 6400;
        record->active = -1;
        *in->type8 = 0;
        record->target_ship = (uint8_t)i;
        if (ship->flags & 0x4000) { sample = 24; gain = 8000; }
        if (ship->flags_ec & 0x20000) { sample = 25; gain = 6400; }
        play(in, sample, position, gain);
        return;
    }

    if (section->flags & 2) return;
    for (int32_t i = 0; i < section->face_count; ++i) {
        const TrackFace *wall = face_at(circuit, section->face + i);
        const TrackPoint *p = first_point(circuit, wall);
        const VECTOR origin = {p->vx, p->vy, p->vz, 0};
        if (ship_effect_plane_distance(in->gte, origin, position, wall->normal) <= 0 &&
            !(wall->flags & 1)) {
            record->active = -2;
            ship_weapon_scene_impact(weapons, record, origin, wall->normal);
            *in->type8 = 0;
            play(in, 4, position, 8160);
            ship_bird_wake(in->birds, section);
            return;
        }
    }
}
