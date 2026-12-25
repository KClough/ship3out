/* Shared between the full retail capture and the collision-only run. */
#include "surface_contact.h"
#include "wall_response.h"
#include "ship_physics.h"
#include "player_control.h"
#include "ai_control.h"
#include "ship_collision.h"
#include "start_control.h"
#include "ship_update.h"

/* Wall hit 800eac7c and wall scrape 800eb158, appended after the surface
 * contact, alternating: response modes 2, 0, 1 and others; distances around
 * the -50 and -150 clamps, zero and wrapping extremes; spins around zero;
 * speeds around the scrape's 900 turn cap (5600..5607 reach it exactly);
 * unit, full-range and zero normals; flags_ec bit 1 both ways; full-range
 * and moderate positions, velocities and directions; damage inputs as for
 * the mine update; debris rings with masks 127, 15, 0 and 31 at any index;
 * and one or two cameras. */
static unsigned wall_calls, wall_responses, wall_clamped, wall_capped, wall_quiet, wall_wrecks;
/* The world shared by the wall tests: the racers and ships, the damage
 * inputs (as for the mine update), the debris ring and the response mode. */
typedef struct {
    bool two;
    int32_t mode, walk_mode, challenge, phase, target;
    uint16_t count;
    int8_t control;
    RaceFlags flags;
    DebrisRing debris;
    uint32_t random;
    /* fractions, levels, wrecks and the 5, 11 and last timers */
    int32_t arrays[6][15];
    Ship before[15];
    Racer racers_before[15];
    DebrisRecord debris_before[128];
    int32_t debris_index_before, wrecks_before[15];
} WallWorld;
static void wall_damage_draw(WallWorld *w, unsigned n)
{
    w->count = (uint16_t)(n % 29 == 0 ? 0 : n % 13 == 0 ? 1 + game_random() % 14 : 15);
    w->walk_mode = n % 11 == 0 ? 1 : (int32_t[]){0,2,-1}[game_random() % 3];
    memset(&w->flags, 0xc4, sizeof w->flags);
    w->flags.zero_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
    w->flags.shield_gate = (uint8_t)(game_random() % 4 == 0 ? 1 + game_random() % 255 : 0);
    w->challenge = game_random() % 3 == 0 ? (int32_t)(game_random() | 1u) : 0;
    w->phase = (int32_t[]){1,6,7,8}[game_random() % 4];
    w->target = (int32_t)(game_random() % 16) - 1;
    w->control = (int8_t)((int32_t)(game_random() % 7) - 1);
}
static void wall_debris_draw(WallWorld *w, unsigned n, const int32_t masks[4])
{
    for (unsigned b = 0; b < sizeof game->missile_debris; ++b) ((uint8_t *)game->missile_debris)[b] = (uint8_t)game_random();
    w->debris = (DebrisRing){.mask = masks[game_random() % 4], .records = game->missile_debris};
    w->debris.index = n % 19 == 0 ? (int32_t)game_random() : (int32_t)(game_random() % 128);
    (void)game_random(); /* Retired retail +0x08's draw keeps the sequence. */
    w->random = game_random();
}
static void wall_racers_draw(WallWorld *w, unsigned n, bool wide)
{
    static const uint16_t speeds[] = {5599,5600,5607,5608,5615,0,0xffff,63,64};
    static const int32_t energies[] = {0,10,0x4b,0x4c,80,99,100,101};
    static const int32_t wreck_values[] = {-1,-1,-1,0,4,5,15,100};
    for (unsigned i = 0; i < 15; ++i) {
        Racer *r = &game->racers[i];
        uint32_t bits = game_random();
        r->control_type = (uint8_t)(bits % 3 == 2 ? 0x41 : bits % 3);
        r->participant_enabled = (uint8_t)(bits >> 4 & 1 ? 1 : bits >> 5 & 3);
        r->destroyed = (uint8_t)(bits >> 8 & 3 ? 0 : 1 + (bits >> 10 & 0x7f));
        r->f34c = game_random(); r->f39c = damage_other;
        r->feedback = (ShipRacerFeedback){(int32_t)(game_random() & 1), (int32_t)game_random(),
            (int32_t)game_random(), (int32_t)(game_random() % 0x20000), (int32_t)(game_random() % 4) - 1,
            (int32_t)game_random()};
        Ship *s = &game->ships[i];
        s->handler = NULL; s->section = NULL; s->last_section = NULL;
        s->pos = (VECTOR){hazard_coordinate(wide, 20000), hazard_coordinate(wide, 2000),
                          hazard_coordinate(wide, 20000), (int32_t)game_random()};
        s->vel = (VECTOR){hazard_coordinate(wide, 100000), hazard_coordinate(wide, 100000),
                          hazard_coordinate(wide, 100000), (int32_t)game_random()};
        for (unsigned a = 0; a < 3; ++a) {
            s->dir[a] = wide ? (int32_t)game_random() : (int32_t)(game_random() % 8192) - 4096;
            s->rate[a] = (int16_t)game_random();
        }
        s->speed = n % 3 ? speeds[game_random() % 9] : (uint16_t)game_random();
        s->thrust_scalar = (int16_t)(game_random() % 600 - 100);
        s->base_max_thrust = (int16_t)(game_random() % 600 - 100);
        s->cls = (uint8_t)(game_random() % 8);
        s->flags = game_random() & ~0x4000u;
        if (game_random() % 4 == 0) s->flags |= 0x4000;
        s->flags_ec = game_random() & ~(1u | 0x8000u | 0x10000u);
        if (game_random() % 2) s->flags_ec |= 1;
        if (game_random() % 6 == 0) s->flags_ec |= 0x8000;
        if (game_random() % 4 == 0) s->flags_ec |= 0x10000;
        s->ship_index = game_random() % 4 ? (uint8_t)i : (uint8_t)(game_random() % 15);
        bits = game_random();
        const int32_t level = energies[bits % 8];
        w->arrays[0][i] = bits >> 4 & 7 ? level * 256 + (int32_t)(bits >> 8 & 0xff) - 0x80 : (int32_t)game_random();
        w->arrays[1][i] = energies[game_random() % 8]; w->arrays[2][i] = wreck_values[game_random() % 8];
        w->arrays[3][i] = (int32_t)game_random(); w->arrays[4][i] = (int32_t)game_random();
        w->arrays[5][i] = (int32_t)(game_random() % 120);
    }
}
static void wall_begin(WallWorld *w, uint32_t tag, unsigned n)
{
    geometry_begin(); emit(tag); emit(n);
    memcpy(w->before, game->ships, sizeof w->before);
    memcpy(w->racers_before, game->racers, sizeof w->racers_before);
    memcpy(w->debris_before, game->missile_debris, sizeof w->debris_before);
    w->debris_index_before = w->debris.index;
    memcpy(w->wrecks_before, w->arrays[2], sizeof w->wrecks_before);
}
static ShipDamage wall_damage(WallWorld *w)
{
    return (ShipDamage){game->racers, game->ships, w->count, w->walk_mode, &w->flags, w->challenge, w->phase,
                        w->target, w->control, w->arrays[0], w->arrays[1], w->arrays[2], w->arrays[3],
                        w->arrays[4], w->arrays[5], damage_chase, sound, spatial, 0, 0};
}
static void wall_capture(const WallWorld *w)
{
    emit(w->random); emit((uint32_t)w->debris.index);
    for (unsigned i = 0; i < 128; ++i) {
        if (i > (uint32_t)w->debris.mask) {
            assert(!memcmp(&game->missile_debris[i], &w->debris_before[i], sizeof w->debris_before[i]));
            continue;
        }
        uint32_t words[12]; memcpy(words, &game->missile_debris[i], sizeof words);
        for (unsigned k = 0; k < 12; ++k) emit(words[k]);
    }
    for (unsigned k = 0; k < 6; ++k)
        for (unsigned i = 0; i < 15; ++i) emit((uint32_t)w->arrays[k][i]);
    for (unsigned j = 0; j < 15; ++j) {
        Ship sa = game->ships[j], sb = w->before[j];
        const uint32_t ship_words[] = {(uint32_t)sa.pos.vx, (uint32_t)sa.pos.vy, (uint32_t)sa.pos.vz,
            (uint32_t)sa.vel.vx, (uint32_t)sa.vel.vy, (uint32_t)sa.vel.vz, (uint16_t)sa.rate[0],
            sa.speed, (uint16_t)sa.thrust_scalar, sa.flags, sa.flags_ec};
        for (unsigned k = 0; k < 11; ++k) emit(ship_words[k]);
        sa.pos = sb.pos; sa.vel = sb.vel; sa.rate[0] = sb.rate[0]; sa.speed = sb.speed;
        sa.thrust_scalar = sb.thrust_scalar; sa.flags = sb.flags; sa.flags_ec = sb.flags_ec;
        assert(!memcmp(&sa, &sb, sizeof sa));
        Racer ra = game->racers[j], rb = w->racers_before[j];
        const ShipRacerFeedback *fb = &ra.feedback;
        const int32_t lanes[] = {fb->enabled, fb->request_value, fb->request_priority,
                                 fb->effect_value, fb->effect_priority, fb->effect_payload};
        for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
        assert(ra.f39c == damage_chase || ra.f39c == damage_other);
        emit(ra.f34c); emit(ra.f39c == damage_chase);
        ra.feedback = rb.feedback; ra.f34c = rb.f34c; ra.f39c = rb.f39c;
        assert(!memcmp(&ra, &rb, sizeof ra));
    }
}
static void wall_cameras_draw(WallWorld *w, unsigned n)
{
    w->two = n >> 1 & 1;
    input->geometry.selected[0] = (int32_t)(n >> 2 & 1); input->geometry.selected[1] = (int32_t)(n >> 3 & 1);
    for (unsigned i = 0; i < 2; ++i) {
        input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
        input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
        input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
        input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
    }
}
static const int32_t wall_modes[] = {2,2,2,0,1,3,-1,2};
static void wall_response_cases(void)
{
    static const int32_t distances[] = {-151,-150,-149,-51,-50,-49,-100,0,1,-1,49,300,-300,-0x10000,
                                        INT32_MIN,INT32_MAX,-0x4000001,0x4000000};
    static const int32_t spins[] = {1,0,-1,INT32_MIN,INT32_MAX,2};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365},{0,0,0}};
    static const int32_t masks[] = {127,15,0,31};
    static WallWorld w;
    for (unsigned n = 0; n < 2400; ++n) {
        const bool scrape = n & 1;
        geometry_prepare(); memset(game, 0x3b, sizeof *game);
        const bool wide = n % 16 == 7;
        wall_cameras_draw(&w, n);
        w.mode = wall_modes[game_random() % 8];
        const int32_t distance = n % 9 == 4 ? (int32_t)game_random() : distances[game_random() % 18];
        const int32_t spin = spins[game_random() % 6];
        wall_damage_draw(&w, n);
        const unsigned slot = n / 2 % 15, f = game_random() % 64;
        TrackFace *face = &game->faces[f];
        for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
        if (n % 5) {
            const int16_t *normal = normals[game_random() % 9];
            const int16_t sign = game_random() % 2 ? -1 : 1;
            face->normal = (Normal){(int16_t)(sign * normal[0]), (int16_t)(sign * normal[1]),
                                    (int16_t)(sign * normal[2])};
        }
        const VECTOR position = {(int32_t)game_random(), (int32_t)game_random(), (int32_t)game_random(),
                                 (int32_t)game_random()};
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, wide);

        wall_begin(&w, 45, n);
        TrackFace faces_before[64];
        memcpy(faces_before, game->faces, sizeof faces_before);
        const ShipDamage damage = wall_damage(&w);
        const ShipWallResponse in = {&damage, &input->cameras[input->geometry.selected[0]],
                                     w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                     w.mode, &w.debris, &w.random, false};
        if (scrape)
            ship_wall_scrape(&game->ships[slot], face, NULL, spin, distance, 0, &in);
        else
            ship_wall_hit(&game->ships[slot], face, spin, distance, position, &in);
        assert(w.debris.records == game->missile_debris);
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        wall_capture(&w);
        assert(w.debris.index == (scrape ? (int32_t)(((uint32_t)w.debris_index_before + 8u) & (uint32_t)w.debris.mask)
                                         : w.debris_index_before));
        const Ship *was = &w.before[slot];
        const int32_t strength = (int32_t)(0u - (uint32_t)distance);
        ++wall_calls;
        wall_responses += w.mode == 2;
        wall_clamped += w.mode == 2 && (strength < 50 || strength > 150);
        wall_capped += scrape && w.mode == 2 && (was->speed >> 3) + 200 > 900;
        wall_quiet += (was->flags_ec & 1) != 0;
        wall_wrecks += w.arrays[2][was->ship_index] != w.wrecks_before[was->ship_index];
        geometry_snapshot();
    }
    assert(wall_responses && wall_clamped && wall_capped && wall_quiet && wall_wrecks);
}
/* Wall contact pass 800ecb6c over a planar strip: 16 columns of two
 * points make 15 quads, face i using quad i % 15 with point[0..1] its top
 * edge and point[2..3] its bottom edge, so 800eaa04's corner order goes
 * round the quad (every ninth case scrambles the corners and may keep random
 * normals). Faces 0..59 take random flag bits and 60..63 none, and a flag-1
 * face is forced within 8 faces of the section's first, so every walk ends
 * inside the 64 faces. The side and nose probes sit near the plane, inside or
 * just outside a quad. */
enum { WALL_PROBES = 0x80077000 };
static const int16_t strip_normals[][3] = {{4096,0,0},{0,0,4096},{2896,0,2896},{-2896,0,2896},{0,4096,0}};
static const int8_t strip_along[][3] = {{0,0,1},{1,0,0},{1,0,-1},{1,0,1},{1,0,0}};
static const int8_t strip_up[][3] = {{0,1,0},{0,1,0},{0,1,0},{0,1,0},{0,0,1}};
typedef struct {
    unsigned orientation;
    int32_t sign, width, height, base[3];
} WallStrip;
static void wall_strip_points(const WallStrip *strip)
{
    const int8_t *along = strip_along[strip->orientation], *up = strip_up[strip->orientation];
    for (int32_t k = 0; k < 16; ++k)
        for (int32_t row = 0; row < 2; ++row)
            game->points[2 * k + row] = (TrackPoint){
                strip->base[0] + along[0] * strip->width * k + up[0] * strip->height * (1 - row),
                strip->base[1] + along[1] * strip->width * k + up[1] * strip->height * (1 - row),
                strip->base[2] + along[2] * strip->width * k + up[2] * strip->height * (1 - row)};
}
static void wall_strip_faces(const WallStrip *strip, bool scrambled)
{
    const int16_t *normal = strip_normals[strip->orientation];
    for (unsigned f = 0; f < 64; ++f) {
        TrackFace *face = &game->faces[f];
        for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
        const int16_t q = (int16_t)(f % 15);
        const int16_t corners[4] = {(int16_t)(2 * q), (int16_t)(2 * q + 2), (int16_t)(2 * q + 1),
                                    (int16_t)(2 * q + 3)};
        for (unsigned k = 0; k < 4; ++k)
            face->point[k] = scrambled ? (int16_t)(game_random() % 32) : corners[k];
        if (!scrambled || game_random() % 2)
            face->normal = (Normal){(int16_t)(strip->sign * normal[0]), (int16_t)(strip->sign * normal[1]),
                                    (int16_t)(strip->sign * normal[2])};
        face->flags = (uint8_t)((face->flags & ~1u) | (f < 60 && game_random() % 3 == 0));
    }
}
/* A point at quad q's (u, v), depth along the face normal. */
static VECTOR wall_strip_at(const WallStrip *strip, int32_t q, int32_t u, int32_t v, int32_t depth, int32_t pad)
{
    const int8_t *along = strip_along[strip->orientation], *up = strip_up[strip->orientation];
    const int16_t *normal = strip_normals[strip->orientation];
    int32_t c[3];
    for (unsigned a = 0; a < 3; ++a)
        c[a] = strip->base[a] + along[a] * (strip->width * q + u) + up[a] * v + strip->sign * normal[a] * depth / 4096;
    return (VECTOR){c[0], c[1], c[2], pad};
}

static unsigned pass_calls, pass_results[3], pass_gated, pass_near_gate, pass_alternate, pass_all, pass_scrapes,
    pass_softs;
static void wall_contact_cases(void)
{
    /* -0x7ff7 is the lowest count that the start (at most 9) cannot wrap
     * into a scan past the 64 faces. */
    static const int16_t face_counts[] = {-0x7ff7,-1,0,1,2,3,4,5,6,7,8,12,20,24};
    static const uint8_t tracks[] = {16,19,22,0,15,17,21,23};
    static const int16_t level_values[] = {0,99,100,101,150,199,200,201,-1,INT16_MAX,INT16_MIN};
    static const int32_t masks[] = {127,15,31,63};
    static WallWorld w;
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x5d, sizeof *game);
        const bool wide = n % 16 == 9;
        wall_cameras_draw(&w, n);
        w.mode = wall_modes[game_random() % 8];
        wall_damage_draw(&w, n);
        w.flags.height_gate = (uint8_t)(game_random() % 2 ? 0 : 1 + game_random() % 255);
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, wide);
        WallStrip strip;
        strip.orientation = game_random() % 5;
        const unsigned slot = game_random() % 15;
        strip.sign = game_random() % 2 ? -1 : 1;
        strip.width = (int32_t[]){400,1000,3000}[game_random() % 3];
        strip.height = (int32_t[]){300,1500}[game_random() % 2];
        const int32_t mode = (int32_t[]){1,0,1,2,-1}[game_random() % 5];
        const uint8_t track = tracks[game_random() % 8];
        int16_t levels[2];
        for (unsigned i = 0; i < 2; ++i) levels[i] = level_values[game_random() % 11];
        for (unsigned a = 0; a < 3; ++a) strip.base[a] = (int32_t)(game_random() % 20001) - 10000;
        wall_strip_points(&strip);
        wall_strip_faces(&strip, n % 9 == 0);
        Section *section = &game->sections[0];
        section->branch = section->prev = section->next = NULL; section->objects = NULL;
        for (unsigned k = 0; k < 3; ++k) section->visibility_lists[k] = NULL;
        section->face = (int16_t)(game_random() % 16);
        section->face_count = face_counts[game_random() % 14];
        section->flags = (uint8_t)game_random();
        if (game_random() % 2) section->flags &= (uint8_t)~0xcu;
        for (unsigned a = 0; a < 3; ++a)
            section->pos[a] = (int32_t)((uint32_t)strip.base[a] + (uint32_t)hazard_coordinate(wide, 4000));
        game->faces[section->face + (int16_t)(game_random() % 8)].flags |= 1;
        game->circuit = (Circuit){32, 64, 1, game->points, game->faces, game->sections, 0, 0, {0}};
        VECTOR probe[4];
        for (unsigned i = 0; i < 4; ++i) {
            const int32_t q = (int32_t)(game_random() % 15);
            const int32_t u = (int32_t)(game_random() % (uint32_t)(strip.width * 3 / 2)) - strip.width / 4;
            const int32_t v = (int32_t)(game_random() % (uint32_t)(strip.height * 3 / 2)) - strip.height / 4;
            const int32_t depth = i == 0 ? (int32_t)(game_random() % 8001) - 4000
                                : n % 7 == 3 ? (int32_t)(game_random() % 41) - 20
                                : (int32_t)(game_random() % 601) - 450;
            probe[i] = wall_strip_at(&strip, q, u, v, depth, (int32_t)game_random());
        }
        const TrackFace *first = &game->faces[section->face];
        while (!(first->flags & 1)) ++first;
        const int32_t top = game->points[first->point[0]].vy;
        if (n % 4 == 1)
            probe[0].vy = (int32_t)((uint32_t)top - 0x5dcu - game_random() % 3);
        else if (n % 23 == 0)
            probe[0].vy = (int32_t)game_random();
        const bool near_gate = (uint32_t)((uint32_t)top - (uint32_t)probe[0].vy) - 0x5dcu < 3u;
        const bool gated = w.flags.height_gate && (int32_t)((uint32_t)top - (uint32_t)probe[0].vy) >= 0x5dd;

        wall_begin(&w, 46, n);
        TrackFace faces_before[64]; TrackPoint points_before[32];
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        const Section section_before = *section;
        const int16_t levels_before[2] = {levels[0], levels[1]};
        int32_t result;
        const ShipDamage damage = wall_damage(&w);
        const ShipWallContact in = {{&damage, &input->cameras[input->geometry.selected[0]],
                                     w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                     w.mode, &w.debris, &w.random, false},
                                    &game->circuit, track, input->geometry.selected[0], levels, geometry_gte, NULL, 0};
        result = ship_wall_contact(&game->ships[slot], probe, section, mode, &in);
        assert(w.debris.records == game->missile_debris);
        assert(!memcmp(section, &section_before, sizeof section_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        assert(result >= -1 && result <= 1 && (!gated || result == -1));
        wall_capture(&w);
        emit((uint32_t)result); emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1] << 16);
        ++pass_calls; ++pass_results[result + 1];
        pass_gated += gated; pass_near_gate += near_gate && w.flags.height_gate;
        pass_alternate += (track == 16 || track == 19 || track == 22) && section->face_count >= 5;
        pass_all += section->face_count >= 7;
        pass_scrapes += w.debris.index != w.debris_index_before;
        pass_softs += levels[0] != levels_before[0] || levels[1] != levels_before[1];
        geometry_snapshot();
    }
    assert(pass_results[0] > pass_gated && pass_gated && pass_results[1] && pass_results[2] && pass_near_gate &&
           pass_alternate && pass_all && pass_scrapes && pass_softs);
}
/* Wall collision 800ed48c over the contact pass's strip and an eight-section
 * ring. Sections branch to ring sections (retail -1 for none, native NULL);
 * at least one never does, so every walk ends. Each section's face range
 * meets a flag-1 face within 8 faces. The ship sits near the strip with
 * moderate side vectors, so its probes reach the faces; every fourth case
 * puts it at the height gate's edge for the first section tested. */
static unsigned collision_calls, collision_paths[5], collision_branching, collision_ahead, collision_scrapes,
    collision_softs, collision_near_gate;
static void wall_collision_cases(void)
{
    static const int16_t face_counts[] = {-0x7ff7,-1,0,1,2,4,5,6,7,8,12,20,24};
    static const uint8_t tracks[] = {16,19,22,0,15,17,21,23};
    static const int16_t level_values[] = {0,99,100,101,150,199,200,201,-1,INT16_MAX,INT16_MIN};
    static const int32_t masks[] = {127,15,31,63};
    static const uint8_t flag_bits[] = {0,0,4,8,0xc,0};
    static WallWorld w;
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x6e, sizeof *game);
        const bool wide = n % 16 == 11;
        wall_cameras_draw(&w, n);
        w.mode = wall_modes[game_random() % 8];
        wall_damage_draw(&w, n);
        w.flags.height_gate = (uint8_t)(game_random() % 2 ? 0 : 1 + game_random() % 255);
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, wide);
        WallStrip strip;
        strip.orientation = game_random() % 5;
        strip.sign = game_random() % 2 ? -1 : 1;
        strip.width = (int32_t[]){400,1000,3000}[game_random() % 3];
        strip.height = (int32_t[]){300,1500}[game_random() % 2];
        for (unsigned a = 0; a < 3; ++a) strip.base[a] = (int32_t)(game_random() % 20001) - 10000;
        wall_strip_points(&strip);
        wall_strip_faces(&strip, n % 9 == 0);
        const unsigned slot = game_random() % 15;
        const uint8_t track = tracks[game_random() % 8];
        int16_t levels[2];
        for (unsigned i = 0; i < 2; ++i) levels[i] = level_values[game_random() % 11];
        const int16_t point[2] = {(int16_t)(game_random() % 32), (int16_t)(game_random() % 32)};
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            Section *section = &ring[k];
            section->prev = &ring[(k + 7) % 8]; section->next = &ring[(k + 1) % 8];
            section->objects = NULL;
            for (unsigned i = 0; i < 3; ++i) section->visibility_lists[i] = NULL;
            section->branch = game_random() % 2 ? &ring[game_random() % 8] : NULL;
            section->face = (int16_t)(game_random() % 16);
            section->face_count = face_counts[game_random() % 13];
            section->flags = (uint8_t)((game_random() & ~0xcu) | flag_bits[game_random() % 6]);
            for (unsigned a = 0; a < 3; ++a)
                section->pos[a] = (int32_t)((uint32_t)strip.base[a] + (uint32_t)hazard_coordinate(wide, 4000));
            game->faces[section->face + (int16_t)(game_random() % 8)].flags |= 1;
        }
        ring[game_random() % 8].branch = NULL;
        const unsigned at = game_random() % 8;
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};
        Ship *ship = &game->ships[slot];
        ship->section = &ring[at];
        {
            const int32_t q = (int32_t)(game_random() % 15);
            const int32_t u = (int32_t)(game_random() % (uint32_t)(strip.width * 3 / 2)) - strip.width / 4;
            const int32_t v = (int32_t)(game_random() % (uint32_t)(strip.height * 3 / 2)) - strip.height / 4;
            const int32_t depth = (int32_t)(game_random() % 801) - 500;
            ship->pos = wall_strip_at(&strip, q, u, v, depth, (int32_t)game_random());
        }
        ship->lateral_x = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->lateral_y = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->lateral_z = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        const Section *own = ship->section;
        const unsigned path = own->flags & 8 ? 0 : own->flags & 4 ? 1 : own->next->branch ? 2
                            : own->prev->branch ? 3 : 4;
        if (n % 4 == 1) {
            const Section *first = path == 0 || path == 3 ? own->next : path == 4 ? own : own->prev;
            const TrackFace *face = &game->faces[first->face];
            while (!(face->flags & 1)) ++face;
            ship->pos.vy = game->points[face->point[0]].vy - 0x5dc - (int32_t)(game_random() % 3);
            ++collision_near_gate;
        }

        wall_begin(&w, 47, n);
        TrackFace faces_before[64]; TrackPoint points_before[32]; Section ring_before[8];
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        memcpy(ring_before, ring, sizeof ring_before);
        const int16_t levels_before[2] = {levels[0], levels[1]};
        const ShipDamage damage = wall_damage(&w);
        const ShipWallContact in = {{&damage, &input->cameras[input->geometry.selected[0]],
                                     w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
                                     w.mode, &w.debris, &w.random, false},
                                    &game->circuit, track, input->geometry.selected[0], levels, geometry_gte, NULL, 0};
        ship_wall_collision(ship, point, &in);
        assert(w.debris.records == game->missile_debris);
        assert(!memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        wall_capture(&w);
        emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1] << 16);
        ++collision_calls; ++collision_paths[path];
        collision_branching += own->branch != NULL;
        collision_ahead += (game->ships[slot].flags & 8) != 0;
        collision_scrapes += w.debris.index != w.debris_index_before;
        collision_softs += levels[0] != levels_before[0] || levels[1] != levels_before[1];
        geometry_snapshot();
    }
    for (unsigned k = 0; k < 5; ++k) assert(collision_paths[k]);
    assert(collision_branching && collision_ahead && collision_ahead < collision_calls && collision_scrapes &&
           collision_softs);
}

static unsigned pair_calls, pair_hits, pair_models, pair_sounds, pair_debris, pair_scans;
static void pair_collision_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4] = {127,15,31,63};
    static const int32_t distances[] = {0,1,7,8,639,640,641,959,960,961,-639,-640,-959,-960,1200};
    enum { COL_MODELS=0x800b0000, COL_TRANSFORMS=0x800b0100,
           COL_VERTICES=0x800b0200, COL_PRIMITIVES=0x800b0300 };
    for (unsigned n=0;n<3000;++n) {
        geometry_prepare(); *game=(GameInput){0};
        wall_cameras_draw(&w,n); wall_damage_draw(&w,n); w.control=(int8_t)(n%4);
        wall_debris_draw(&w,n,masks); wall_racers_draw(&w,n,false);
        const bool scan=n>=2400;
        const int32_t first=(int32_t)(n%15), second=n%16==0 ? first : (int32_t)((n/15)%15);
        const int16_t order_count=(int16_t)(1+game_random()%15);
        for (unsigned j=0;j<15;++j) {
            Ship *s=&game->ships[j];
            s->mass=n%11==0 ? -1 : (int16_t[]){1,2,80,100,32767}[game_random()%5];
            s->grid_slot=(int16_t)(j%2);
            for (unsigned a=0;a<3;++a) s->angle[a]=n%9==0 ? (int16_t)(game_random()&4095) : 0;
            if (n%4==0) {
                s->vel.vx=(int32_t)game_random(); s->vel.vy=(int32_t)game_random(); s->vel.vz=(int32_t)game_random();
            }
            s->view_mask=(uint8_t)game_random();
            if (n%8==2) s->view_mask=0xff;
            if (scan && n%5==0) { s->pos.vx=0; s->pos.vy=0; s->pos.vz=0; }
            game->racers[j].control_type=n%4==0 ? 0 : n%4==1 ? 1 : (uint8_t)(j%2);
            game->racers[j].local_view_slot=(uint8_t)(game_random()%4);
            game->order[j].ship_index=(int16_t)((j+n/15)%15);
        }
        if (!scan) {
            game->ships[second].pos=(VECTOR){1000,-100,500,game->ships[second].pos.pad};
            if (first!=second) game->ships[first].pos=(VECTOR){1000+distances[n%15],-100,500,game->ships[first].pos.pad};
        }
        ObjectHeader models[2]={0}, *table[2]={&models[0],&models[1]};
        TransformObject transforms[2]; memset(transforms,0x5b,sizeof transforms);
        VariableRecordTableEntry vertices[8]={
            {-128,-128,0},{128,-128,0},{0,128,0},{0,0,0},
            {-64,-64,-64},{64,-64,64},{0,64,64},{0,0,-64}};
        uint8_t primitives[56]; memset(primitives,0xa7,sizeof primitives);
        static const uint8_t kinds[4]={1,5,2,6}, index_offset[4]={4,4,16,12};
        for (unsigned m=0;m<2;++m) {
            transforms[m].parent=NULL;
            models[m].transform=&transforms[m]; models[m].list.table=&vertices[m*4];
            models[m].list.records=(VariableRecord *)(primitives+m*28);
            models[m].list.count=n%7==0 ? 0 : 1; models[m].list.vertex_count=4;
            const unsigned kind=(n+m)%4; uint8_t *p=primitives+m*28;
            p[0]=kinds[kind]; p[index_offset[kind]]=0; p[index_offset[kind]+1]=1; p[index_offset[kind]+2]=2;
        }
        if (n%17==0) models[1].transform=&transforms[0];
        const ObjectHeader models_before[2]={models[0],models[1]};
        const int32_t probes_before=(int32_t[]){0,1,2,-1,INT32_MIN,INT32_MAX}[game_random()%6];
        int32_t probes=probes_before;
        wall_begin(&w,52,n); emit(scan); emit((uint32_t)first); emit((uint32_t)second);
        ShipSoundChannel channels_before[24]; ShipSoundSlot slots_before[24];
        memcpy(channels_before,sound->channels,sizeof channels_before);
        memcpy(slots_before,sound->slots,sizeof slots_before);
        const ShipDamage damage=wall_damage(&w);
        const ShipWallResponse response={&damage,&input->cameras[input->geometry.selected[0]],
            w.two ? &input->cameras[input->geometry.selected[1]] : NULL,w.mode,&w.debris,&w.random,false};
        const ShipCollision in={.response=&response, .models=table, .probes=&probes, .gte=geometry_gte,
            .viewed=input->geometry.selected[0], .other_viewed=input->geometry.selected[1]};
        Gte other; memset(&other,0x99,sizeof other); const Gte other_before=other;
        ship_psyz_gte_bind(&other);
        if (scan) ship_collision_scan(game->ships,second,game->order,order_count,&in);
        else ship_pair_collision(game->ships,first,second,&in);
        assert(ship_psyz_gte_bind(geometry_gte)==&other && !memcmp(&other,&other_before,sizeof other));
        assert(!memcmp(models,models_before,sizeof models));
        emit((uint32_t)probes);
        for (unsigned m=0;m<2;++m) {
            uint32_t prefix[17]; memcpy(prefix,&transforms[m],sizeof prefix);
            for (unsigned k=0;k<17;++k) emit(prefix[k]);
            assert(transforms[m].parent==NULL);
            emit((uint32_t)transforms[m].unknown_48); emit((uint32_t)transforms[m].unknown_4c);
        }
        pair_calls++; pair_scans+=scan; pair_hits+=(game->ships[second].flags&0x80)!=0;
        pair_models+=probes_before==0 && probes==1;
        pair_sounds+=memcmp(sound->channels,channels_before,sizeof channels_before)!=0 ||
                     memcmp(sound->slots,slots_before,sizeof slots_before)!=0;
        pair_debris+=w.debris.index!=w.debris_index_before;
        wall_capture(&w); geometry_snapshot();
    }
    printf("inter-ship collision: %u calls (%u scans, %u contacts, %u precise tests, %u sound-state changes, %u debris changes)\n",
           pair_calls,pair_scans,pair_hits,pair_models,pair_sounds,pair_debris);
    assert(pair_hits && pair_models && pair_sounds && pair_debris);
}

static void player_alternate(ViewCamera *c, Racer *r) { (void)c; (void)r; abort(); }
static void player_chase(ViewCamera *c, Racer *r) { (void)c; (void)r; abort(); }

static uint32_t frame_section_id(const Section *section)
{
    if (!section) return 0;
    for (unsigned i=0;i<8;++i) if (section==&game->ring[i]) return i+1;
    abort();
}
static uint32_t frame_handler_id(void (*handler)())
{
    if (!handler) return 0;
    if (handler==ship_start_control) return 0x801196cc;
    if (handler==ship_ai_hover) return 0x800e5088;
    if (handler==ship_player_control) return 0x80119d50;
    if (handler==ship_ai_control) return 0x800e2d00;
    if (handler==ship_track_return) return 0x800ef810;
    abort();
}
static uint32_t frame_camera_id(void (*handler)(ViewCamera *,Racer *))
{
    if (handler==damage_other) return 0;
    if (handler==damage_chase) return 0x800ea0c8;
    if (handler==handler0) return 0x800e9510;
    if (handler==handler1) return 0x800ea760;
    if (handler==player_chase) return 0x800e8e14;
    if (handler==player_alternate) return 0x800e913c;
    abort();
}
static unsigned frame_calls,frame_handlers[5],frame_inactive,frame_compactions,frame_contacts,frame_resets;
static void frame_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4]={127,15,31,63};
    static void (*const handlers[5])()={ship_start_control,ship_ai_hover,ship_player_control,ship_ai_control,ship_track_return};
    enum { FRAME_MODELS=0x800b0000,FRAME_TRANSFORMS=0x800b0100,
           FRAME_VERTICES=0x800b0200,FRAME_PRIMITIVES=0x800b0300,FRAME_RESETS=0x800b1000 };
    for (unsigned n=0;n<300;++n) {
        geometry_prepare(); *game=(GameInput){0};
        wall_cameras_draw(&w,n); wall_damage_draw(&w,n); wall_debris_draw(&w,n,masks); wall_racers_draw(&w,n,false);
        w.control=0; w.mode=2; w.phase=n%3==0 ? 1 : 6; w.flags.height_gate=0;
        WallStrip strip={4,1,1000,1500,{0,0,0}};
        wall_strip_points(&strip); wall_strip_faces(&strip,false); game->faces[0].flags|=1;
        Section *ring=game->ring;
        for (unsigned k=0;k<8;++k) {
            ring[k]=(Section){0}; ring[k].prev=&ring[(k+7)%8]; ring[k].next=&ring[(k+1)%8];
            ring[k].pos[0]=(int32_t)k*2000-10000; ring[k].face_count=2; ring[k].route=(uint16_t)k;
            ring[k].flags=k==3 ? 2 : 0;
        }
        game->circuit=(Circuit){32,64,8,game->points,game->faces,ring,0,0,{0}};
        int16_t count=(int16_t[]){0,1,2,3,7,15}[n%6], count_before=count;
        int16_t entrants[15]; int32_t wander[15],countdown=(int32_t)game_random(),launch=(int32_t)game_random();
        int8_t started=(int8_t)game_random(); int32_t probes=(int32_t)(1+game_random()%100);
        int32_t random=(int32_t)(game_random()|1u), durations[13];
        const int32_t random_a=(int32_t)game_random(),random_b=(int32_t)game_random();
        const int32_t scale=1+(int32_t)(n%3), shift=(int32_t)(n%3);
        const int32_t viewed=input->geometry.selected[0], selected=(int32_t)(n%15);
        uint8_t divisor=1,reserved=0,type8=0; int16_t levels[2]={0,0};
        RacerResetBlock resets[2]; memset(resets,0x6b,sizeof resets);
        const RacerResetBlock resets_before[2]={resets[0],resets[1]};
        SpeedClass speed_class={0}; speed_class.route=0;
        for (unsigned k=0;k<13;++k) durations[k]=20+(int32_t)k;
        for (unsigned k=0;k<15;++k) wander[k]=(int32_t)(game_random()%257)-128;
        for (unsigned j=0;j<15;++j) {
            entrants[j]=(int16_t)j;
            game->order[j]=(ShipListEntry){(int16_t)game_random(),(int16_t)((j+n/6)%15)};
            game->laps[j].pos=(int16_t)(n%4==0 ? 10 : j*3);
            Ship *s=&game->ships[j]; Racer *r=&game->racers[j];
            s->section=&ring[0]; s->last_section=&ring[7]; s->ship_index=(uint8_t)j; s->grid_slot=(int16_t)(j%2);
            s->lap_slot=(int16_t)j; s->flags=0x40 | (n%2 ? 0x80u : 0u); s->flags_ec=0;
            if (n%11==0 || (j+n)%7==0) s->flags_ec=0x8000;
            s->pos=(VECTOR){500+(int32_t)j*5,100,500+(int32_t)j*7,0};
            s->vel=(VECTOR){(int32_t)j*2,0,100,0}; s->dir[0]=0;s->dir[1]=0;s->dir[2]=4096;
            for (unsigned axis=0;axis<3;++axis) { s->angle[axis]=0;s->rate[axis]=0;s->acc[axis]=0;s->thrust[axis]=0; }
            s->mass=140;s->base_drag_divisor=900;s->ground_response_divisor=100;s->steering_response=100;s->yaw_rate_limit=400;
            s->skip_ground_angles=0;s->base_max_thrust=400;s->thrust_scalar=250;s->left_airbrake=s->right_airbrake=0;
            s->speed=4000;s->speed_cap=9000;s->speed_add=20;s->boost=0;s->ship_class=0;
            s->autopilot_time_left=0;s->ai_jump_timer=0;s->hover_force_coefficient=0;s->lap_number=0;s->update_displacement=30;s->active=1;
            s->pickup=0;s->timer=(int32_t[]){332,1,0,75}[(j+n)%4];s->phase0=100;
            s->view_mask=0xff;
            r->control_type=j==0 ? 0 : 1;r->participant_enabled=1;r->local_view_slot=1;r->ship_index=(uint8_t)j;
            r->place=(uint8_t)j;r->flags_0c=(j+n)%3==0 ? 2u : (j+n)%3==1 ? 0x4000u : 0;
            r->pressed_control_flags=(j+n)%4==0 ? 0x1000u : 0;r->previous_control_flags=0;
            r->target_19=128;r->target_1a=128;r->pitch_axis=128;
            r->target[0]=1000;r->target[1]=-500;r->target[2]=0;r->target_section=&ring[0];
            r->wingtip_trail_0=&resets[0];r->wingtip_trail_1=&resets[j==14 || n%7==0 ? 0 : 1];
            w.arrays[2][j]=-1;
            const unsigned kind=(j+n)%5;
            if (kind==4) { s->timer=n%2 ? 500 : 450;s->flags|=1; }
            s->handler=handlers[kind];
        }
        if (n%9==0) { game->racers[14].control_type=0;game->ships[14].flags_ec|=0x8000; }
        for (int16_t k=0;k<count;++k) {
            const int32_t id=game->order[k].ship_index;
            if (!(game->ships[id].flags_ec&0x8000)) frame_handlers[(id+n)%5]++;
        }
        ObjectHeader models[2]={0},*model_table[2]={&models[0],&models[1]};
        TransformObject transforms[2];memset(transforms,0x5b,sizeof transforms);
        VariableRecordTableEntry vertices[8]={{-128,-128,0},{128,-128,0},{0,128,0},{0,0,0},
            {-64,-64,-64},{64,-64,64},{0,64,64},{0,0,-64}};
        uint8_t primitives[24]={0};
        for (unsigned k=0;k<2;++k) {
            transforms[k].parent=NULL;models[k].transform=&transforms[k];
            models[k].list.table=&vertices[k*4];models[k].list.vertex_count=4;models[k].list.count=1;
            models[k].list.records=(VariableRecord *)(primitives+k*12);primitives[k*12]=1;
            primitives[k*12+4]=0;primitives[k*12+5]=1;primitives[k*12+6]=2;
        }
        wall_begin(&w,54,n); emit((uint16_t)count_before);emit((uint32_t)selected);
        const ShipDamage damage=wall_damage(&w);
        const ShipPhysics physics={
            {{&damage,&input->cameras[input->geometry.selected[0]],w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
              w.mode,&w.debris,&w.random, .substepped = false},&game->circuit,0,viewed,levels,geometry_gte,NULL,0},
            {game->racers,w.arrays[2],sound,spatial,&input->cameras[input->geometry.selected[0]],
             w.two ? &input->cameras[input->geometry.selected[1]] : NULL,scale,shift,{0}}, .rescue = ship_track_return};
        const ShipDrain drain={.targeted=game->targeted};
        const ShipWeapons weapons={.records=game->weapons,.ships=game->ships,.racers=game->racers,.durations=durations,
            .sound=sound,.spatial=spatial,.viewed=viewed,.drain=&drain};
        const ShipPickupButtons pickups={{&weapons,&type8,ship_ai_control},&random,&reserved,w.two,0};
        const ShipViewToggle view={game->racers,game->ships,0,w.two,handler0,player_chase,handler1,player_alternate};
        const ShipPlayerControl player = {
            .physics = &physics, .damage = &damage, .view = view,
            .pickups = &pickups, .steering_divisor = &divisor, .thrust_multiplier = 1,
        };
        const ShipAvoidance avoidance={&game->circuit,game->racers,wander,random_a,random_b, .step = {0}};
        ShipAiControl ai={&avoidance,&pickups.install,view,game->laps,game->order,entrants,w.arrays[1],&speed_class,
            geometry_gte,ship_player_control,scale,shift,0,viewed,8,count,0,15,0,0,3, .step = {0}};
        const ShipTrackReturn rescue={game->racers,geometry_gte,scale,shift,viewed,ship_player_control, .step = {0}};
        const ShipStartControl start = {
            .view = view, .wander = wander, .countdown = &countdown, .launch = &launch, .started = &started,
            .viewed = viewed, .speed_scale = scale, .physics_shift = shift,
        };
        const ShipControllers controllers={&player,&ai,&rescue,&start};
        const ShipCollision collision={.response=&physics.wall.response, .models=model_table, .probes=&probes,
            .gte=geometry_gte, .viewed=viewed, .other_viewed=input->geometry.selected[1]};
        const ShipUpdate in={game->racers,game->laps,game->order,&count,&game->circuit,geometry_gte,&controllers,&collision,viewed,selected,w.phase, .player_step = {0}};
        Gte alien;memset(&alien,0x9d,sizeof alien);const Gte alien_before=alien;
        ship_psyz_gte_bind(&alien);ship_update(game->ships,&in);
        assert(ship_psyz_gte_bind(geometry_gte)==&alien && !memcmp(&alien,&alien_before,sizeof alien));
        emit((uint16_t)count);emit((uint32_t)probes);emit(divisor);emit((uint32_t)random);emit(reserved);
        emit((uint32_t)countdown);emit((uint32_t)launch);emit((uint8_t)started);
        for (unsigned j=0;j<15;++j) emit((uint32_t)wander[j]);
        for (unsigned j=0;j<15;++j) {
            emit((uint16_t)game->order[j].lap_position | (uint32_t)(uint16_t)game->order[j].ship_index<<16);
            Ship *s=&game->ships[j];
            for (unsigned offset=0;offset<offsetof(Ship,handler);offset+=4) {uint32_t value;memcpy(&value,(const uint8_t *)s+offset,4);emit(value);}
            emit(frame_handler_id(s->handler));emit(frame_section_id(s->section));emit(frame_section_id(s->last_section));
            for (unsigned offset=offsetof(Ship,flags);offset<sizeof *s;offset+=4) {uint32_t value;memcpy(&value,(const uint8_t *)s+offset,4);emit(value);}
            frame_contacts+=(s->flags&0x80)!=0;
            *s=w.before[j];
            Racer *r=&game->racers[j];const Racer *was=&w.racers_before[j];
            emit(frame_camera_id(r->f39c));emit((uint16_t)r->droid.height | (uint32_t)r->droid.state<<16);
            for (unsigned a=0;a<3;++a) emit((uint32_t)r->target[a]);
            emit(frame_section_id(r->target_section));
            r->f39c=damage_other;w.racers_before[j].f39c=damage_other;r->droid.height=was->droid.height;r->droid.state=was->droid.state;
            memcpy(r->target,was->target,sizeof r->target);r->target_section=was->target_section;
        }
        for (unsigned k=0;k<sizeof resets/4;++k) {uint32_t value;memcpy(&value,(const uint8_t *)resets+k*4,4);emit(value);}
        for (unsigned k=0;k<2;++k) {
            uint32_t prefix[17];memcpy(prefix,&transforms[k],sizeof prefix);
            for (unsigned j=0;j<17;++j) emit(prefix[j]);
            assert(transforms[k].parent==NULL);emit((uint32_t)transforms[k].unknown_48);emit((uint32_t)transforms[k].unknown_4c);
        }
        emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1]<<16);
        frame_calls++;frame_inactive+=n%11==0;frame_compactions+=count!=count_before;
        frame_resets+=memcmp(resets,resets_before,sizeof resets)!=0;
        wall_capture(&w);geometry_snapshot();
    }
    printf("ship frame: %u calls (%u inactive, %u compacted, %u contact flags, %u reset frames; %u/%u/%u/%u/%u controllers)\n",
        frame_calls,frame_inactive,frame_compactions,frame_contacts,frame_resets,
        frame_handlers[0],frame_handlers[1],frame_handlers[2],frame_handlers[3],frame_handlers[4]);
    assert(frame_inactive && frame_compactions && frame_contacts && frame_resets);
    for (unsigned k=0;k<5;++k) assert(frame_handlers[k]);
}

static void report_wall_collisions(void)
{
    printf("wall responses: %u calls (%u in mode 2, %u clamped, %u turn-capped scrapes, %u without feedback, "
           "%u wrecking)\n", wall_calls, wall_responses, wall_clamped, wall_capped, wall_quiet, wall_wrecks);
    printf("wall contact: %u calls (%u returning -1, %u of them height-gated, %u at the gate's edge, %u returning 0, "
           "%u returning 1; %u alternate scans, %u scanning every face, %u scrapes, %u level changes)\n",
           pass_calls, pass_results[0], pass_gated, pass_near_gate, pass_results[1], pass_results[2], pass_alternate,
           pass_all, pass_scrapes, pass_softs);
    printf("wall collision: %u calls (%u from flags 8, %u from flags 4, %u by a branching next, %u by a branching "
           "prev, %u without neighbours; %u on a branching section, %u at the first section's height gate edge, "
           "%u ending with flags bit 3, %u scrapes, %u level changes)\n", collision_calls, collision_paths[0],
           collision_paths[1], collision_paths[2], collision_paths[3], collision_paths[4], collision_branching,
           collision_near_gate, collision_ahead, collision_scrapes, collision_softs);
}
