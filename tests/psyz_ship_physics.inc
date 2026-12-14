/* These retail cases share the PRNG, sound snapshots and ordered byte stream
 * of sound-voices.bin. Independent substep tests live in game_ship_physics.c. */
#include "psyz_ship_collisions.inc"

/* Surface contact 800ec654, appended after the pickup buttons: contacts
 * around 0, 1, 30 and 31 and wrapping extremes; unit and full-range face
 * normals, plus a zero normal that leaves y near the -0x3e80 clamp; wreck
 * counters around 0; both DAT_8018ae94 states; and the gate hazard's speed
 * scales and physics shifts plus 12 and 20 (shift counts 16..31). */
static unsigned contact_calls, contact_ignored, contact_pushes, contact_wrecked, contact_hits, contact_second,
                contact_clamped, contact_raised, contact_near_clamp;
static void surface_contact_cases(void)
{
    static const int32_t contacts[] = {INT32_MIN, -0x10000, -4096, -300, -31, -2, -1, 0, 0, 1, 1, 2, 15, 29,
                                       30, 30, 31, 31, 32, 4096, INT32_MAX};
    static const int32_t speed_scales[] = {1,2,3,4,1,2,-1,0x7fffffff,-2,-300};
    static const int32_t shifts[] = {0,1,2,3,4,5,12,20,26,31,32,-1,INT32_MAX};
    static const int32_t wreck_values[] = {-1, -1, 0, 1, 2, INT32_MIN, INT32_MAX};
    static const int16_t normals[][3] = {{4096,0,0},{0,4096,0},{0,0,4096},{-4096,0,0},{0,-4096,0},
                                         {2896,2896,0},{0,-2896,2896},{2365,2365,2365},{0,0,0}};
    static const uint32_t seconds[] = {1, 0x10000, 0x80000000u};
    static const int32_t vertical[] = {0, 1, 3, 4, -1, -0x3e81, -0x3e80, -0x3e7f, 0x7fffffff, INT32_MIN};
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare(); memset(game, 0x6c, sizeof *game);
        const bool two = n & 1, wide = n % 16 == 5;
        input->geometry.selected[0] = (int32_t)(n >> 1 & 1); input->geometry.selected[1] = (int32_t)(n >> 2 & 1);
        for (unsigned i = 0; i < 2; ++i) {
            input->objects[i].x = (int32_t)(game_random() % 40000) - 20000;
            input->objects[i].y = (int32_t)(game_random() % 4000) - 2000;
            input->objects[i].z = (int32_t)(game_random() % 40000) - 20000;
            input->cameras[i].rot[1] = (int16_t)(game_random() & 4095);
        }
        const uint32_t second = two ? seconds[game_random() % 3] : 0;
        const int32_t speed_scale = speed_scales[game_random() % 10];
        const int32_t physics_shift = shifts[game_random() % 13];
        const int32_t contact = n % 11 == 0 ? (int32_t)game_random() : contacts[game_random() % 21];
        int32_t wrecks[15];
        for (unsigned j = 0; j < 15; ++j)
            wrecks[j] = n % 13 == 0 ? (int32_t)game_random() : wreck_values[game_random() % 7];
        const unsigned slot = n % 15, f = game_random() % 64;
        TrackFace *face = &game->faces[f];
        for (unsigned b = 0; b < sizeof *face; ++b) ((uint8_t *)face)[b] = (uint8_t)game_random();
        if (n % 5) {
            const int16_t *normal = normals[game_random() % 9];
            const int16_t sign = game_random() % 2 ? -1 : 1;
            face->normal = (Normal){(int16_t)(sign * normal[0]), (int16_t)(sign * normal[1]),
                                    (int16_t)(sign * normal[2])};
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *ship = &game->ships[j];
            ship->handler = NULL; ship->section = NULL; ship->last_section = NULL;
            ship->pos = (VECTOR){hazard_coordinate(wide, 20000), hazard_coordinate(wide, 2000),
                                 hazard_coordinate(wide, 20000), (int32_t)game_random()};
            ship->vel = (VECTOR){hazard_coordinate(wide, 100000), hazard_coordinate(wide, 100000),
                                 hazard_coordinate(wide, 100000), (int32_t)game_random()};
            if (game_random() % 4 == 0) ship->vel.vy = vertical[game_random() % 10];
            ship->ship_index = game_random() % 4 ? (uint8_t)j : (uint8_t)(game_random() % 15);
            ShipRacerFeedback *feedback = &game->racers[j].feedback;
            feedback->enabled = (int32_t)(game_random() & 1);
            feedback->request_value = (int32_t)game_random(); feedback->request_priority = (int32_t)game_random();
            feedback->effect_value = game_random() % 3 ? (int32_t)(0x7ffe + game_random() % 4) : (int32_t)game_random();
            feedback->effect_priority = (int32_t)(game_random() % 4) - 1;
            feedback->effect_payload = (int32_t)game_random();
        }

        geometry_begin(); emit(44); emit(n);
        Ship before[15]; Racer racers_before[15]; TrackFace faces_before[64];
        memcpy(before, game->ships, sizeof before); memcpy(racers_before, game->racers, sizeof racers_before);
        memcpy(faces_before, game->faces, sizeof faces_before);
        const ShipSurfaceContact in = {game->racers, wrecks, sound, spatial,
                                       &input->cameras[input->geometry.selected[0]],
                                       second ? &input->cameras[input->geometry.selected[1]] : NULL,
                                       speed_scale, physics_shift, .step = {0}};
        ship_surface_contact(&game->ships[slot], face, contact, &in);
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        for (unsigned j = 0; j < 15; ++j) {
            Ship a = game->ships[j];
            emit((uint32_t)a.vel.vx); emit((uint32_t)a.vel.vy); emit((uint32_t)a.vel.vz);
            a.vel.vx = before[j].vel.vx; a.vel.vy = before[j].vel.vy; a.vel.vz = before[j].vel.vz;
            assert(!memcmp(&a, &before[j], sizeof a));
            const ShipRacerFeedback *fb = &game->racers[j].feedback;
            const int32_t lanes[] = {fb->enabled, fb->request_value, fb->request_priority,
                                     fb->effect_value, fb->effect_priority, fb->effect_payload};
            for (unsigned k = 0; k < 6; ++k) emit((uint32_t)lanes[k]);
            Racer ra = game->racers[j], rb = racers_before[j];
            ra.feedback = rb.feedback;
            assert(!memcmp(&ra, &rb, sizeof ra));
        }
        const Ship *ship = &game->ships[slot], *was = &before[slot];
        ++contact_calls;
        contact_ignored += contact >= 31;
        contact_pushes += contact > 0 && contact < 31;
        contact_wrecked += contact > 0 && contact < 31 && wrecks[was->ship_index] > 0;
        contact_hits += contact <= 0; contact_second += contact <= 0 && two;
        contact_clamped += contact <= 0 && ship->vel.vy == -0x3e80;
        contact_raised += contact <= 0 && was->vel.vy > 0;
        contact_near_clamp += contact <= 0 && was->vel.vy == -0x3e81 && !face->normal.vy;
        geometry_snapshot();
    }
    assert(contact_ignored && contact_pushes && contact_wrecked && contact_hits && contact_second &&
           contact_clamped && contact_raised && contact_near_clamp);
}
/* Off-track projection 800f2278. Every |pos - next| and |at - next| is at
 * least 520, so first * second >= 262209 keeps the inverse cosine inside its
 * table (the lazy aborts are outside this capture). Every sixth case keeps
 * both near 520, the cosine's table edge. Every sixth (from the fourth)
 * takes every axis in 18919..26754, so the squared lengths lie in
 * [2^30, 2^31) and 2 * first * second wraps negative. Every eighth case uses
 * random-word centres. */
static unsigned projection_calls, projection_short, projection_long, projection_wide;
static VECTOR projection_offset(bool short_span, bool long_span)
{
    int32_t words[3];
    for (unsigned a = 0; a < 3; ++a) {
        const int32_t sign = game_random() % 2 ? -1 : 1;
        words[a] = short_span ? (int32_t)(game_random() % 41) - 20
                 : long_span ? sign * (18919 + (int32_t)(game_random() % 7836))
                 : (int32_t)(game_random() % 36001) - 18000;
    }
    if (!long_span) {
        const unsigned axis = game_random() % 3;
        const int32_t sign = game_random() % 2 ? -1 : 1;
        words[axis] = sign * (short_span ? 520 + (int32_t)(game_random() % 41)
                                         : 520 + (int32_t)(game_random() % 17481));
    }
    return (VECTOR){words[0], words[1], words[2], 0};
}
static void projection_cases(void)
{
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare();
        const bool short_span = n % 6 == 1, long_span = n % 6 == 4, wide = n % 8 == 5;
        int32_t next[3], at[3];
        for (unsigned a = 0; a < 3; ++a)
            next[a] = wide ? (int32_t)game_random() : (int32_t)(game_random() % 2000001) - 1000000;
        const VECTOR span = projection_offset(short_span, long_span);
        const VECTOR reach = projection_offset(short_span, long_span);
        const int32_t span_words[3] = {span.vx, span.vy, span.vz}, reach_words[3] = {reach.vx, reach.vy, reach.vz};
        int32_t position[3];
        for (unsigned a = 0; a < 3; ++a) {
            at[a] = (int32_t)((uint32_t)next[a] + (uint32_t)span_words[a]);
            position[a] = (int32_t)((uint32_t)next[a] + (uint32_t)reach_words[a]);
        }
        const VECTOR pos = {position[0], position[1], position[2], (int32_t)game_random()};
        VECTOR out;
        out.vx = (int32_t)game_random(); out.vy = (int32_t)game_random();
        out.vz = (int32_t)game_random(); out.pad = (int32_t)game_random();
        const int32_t pad = out.pad;
        geometry_begin(); emit(48); emit(n);
        ship_section_projection(&out, pos, next, at, geometry_gte);
        assert(out.pad == pad);
        emit((uint32_t)out.vx); emit((uint32_t)out.vy); emit((uint32_t)out.vz);
        ++projection_calls; projection_short += short_span; projection_long += long_span;
        projection_wide += wide;
        geometry_snapshot();
    }
}
/* Physics step 800f04e8 over the wall collision's strip and ring (widths
 * 400 and 1000 keep every coordinate difference below 26754, so no squared
 * length wraps). The next section's centre is moved, when needed, to lie at
 * least 600 from the ship and from the ship's section on some axis, which
 * keeps 800f2278 inside its table off the track. Flags 0x10 and section
 * flag 2 are random, so both branches and the jump test run; every fifth
 * case puts the ship 990..1010 above its section for the backwards rescue.
 * Tracks 0x10, 0x15 and 0x16 take lap slots at every lift ramp edge, and
 * angle[1] sits at -500/-499, -300/-299, 0/-1 and the -700 clamp. Speed
 * scales and physics shifts include 0 and wrapping extremes. The divisors
 * (response, mass, drag) are redrawn away from 0 and -1. Exact cases
 * (n % 4 == 3 without scrambled faces) use an axis-normal strip, where the
 * ship's plane distance is exactly its depth, at the exact_dists edges;
 * half of them use speed scale 0 with a zero heading, so nothing moves and
 * the probe and final distances equal the start; half of the rest also zero
 * the heading. Still cases (n % 3 == 0, neither ramp nor backwards) take
 * an x or z normal at a still_dists depth with a list speed scale and zero
 * heading, velocity and contact strength (hover_force_coefficient), so only y forces
 * act and the probe distance stays exact while the scale shows its effect.
 * Distances 599..601 favour wreck count -1 (the probe's 600
 * test) and 29..31 favour 33 (the activation's 30 test). Ramp cases (n % 8
 * == 7) put tracks 0x10/0x16 mid-ramp (lap slots 0xd0, 0x105, 0xa0) at a
 * yaw edge and a ramp_dists depth with a drawn nonzero-list speed scale.
 * Exact cases clear unknown_13a, draw
 * the wreck count from its -1/32 edges for a type-0 racer, and either hold
 * the ship on a non-jump section or put it off the track exactly 999..1001
 * above the centre of a jump section that follows a non-jump one, heading
 * zero or straight back toward the previous section. Every fiftieth case
 * takes a fixed physics_falls geometry. The reference
 * enters with 80119d50's leftover s2 (0x80170000) and random a1/a2, which
 * the step reads only for a negative boost countdown (never drawn). */
static unsigned physics_calls, physics_off, physics_jump_off, physics_rescues, physics_backwards, physics_replays,
    physics_active, physics_leftover, physics_damped, physics_lifts, physics_settled, physics_rolled, physics_still,
    physics_exact, physics_fixed;
/* Plane distances at the ramp, probe, settle and activation edges. */
static const int32_t exact_dists[] = {29,30,31,75,500,501,525,526,527,599,600,601,700};
static const int32_t wreck_edges[] = {-1,-2,INT32_MIN,31,32,33,33,-1};
static const int32_t ramp_dists[] = {500,501,525,526,527,700};
static const int32_t still_dists[] = {29,30,31,599,600,601};
/* Section spans and ship offsets whose fall magnitude (SquareRoot0, which
 * never returns 32000) is 31988 or 32056, the nearest plain results around
 * the 32000 rescue bound, or 31992 or 32008, reached by a wrapped sum. The
 * last has a level fall (dy 0): shifted it rescues (34992), unshifted it
 * would not. */
typedef struct { int32_t next[3], pos[3]; } PhysicsFall;
static const PhysicsFall physics_falls[] = {
    {{1565,-3542,2903},{3262,572,2583}},      /* 31988 */
    {{2337,1690,1642},{-3758,1795,-2572}},    /* 32056 */
    {{-1080,3535,-310},{7015,-5882,-7881}},   /* 31992 */
    {{-2071,1418,-473},{5567,6236,-2384}},    /* 32008 */
    {{680,0,-3876},{-2210,0,-4623}},          /* 34992, level */
};
static void physics_rescue(void) { abort(); }
static bool physics_far(const int32_t a[3], const int32_t b[3])
{
    for (unsigned k = 0; k < 3; ++k)
        if (a[k] - b[k] >= 600 || b[k] - a[k] >= 600) return true;
    return false;
}
static int16_t physics_lap_slot(uint8_t track)
{
    static const int16_t slots16[] = {0xc3,0xc4,0xca,0xcb,0xd0,0xf4,0xf5,0xfb,0xfc,0xfe,0xff,0x105,0x10b,0x10c};
    static const int16_t slots22[] = {0x88,0x89,0x91,0x92,0xa0,0xaa,0xab,0xb3,0xb4};
    static const int16_t slots21[] = {0x38,0x39,0x3f,0x40,0x45,0x48,0x49,0x4f,0x50,0xd0,0xd1,0xd7,0xd8,0xe0,0xe4,
                                      0xe5,0xeb,0xec};
    if (game_random() % 8 == 0) return (int16_t)game_random();
    return track == 0x10 ? slots16[game_random() % 14] : track == 0x16 ? slots22[game_random() % 9]
         : slots21[game_random() % 18];
}
static void physics_cases(void)
{
    static const int16_t face_counts[] = {-0x7ff7,-1,0,1,2,4,5,6,7,8,12,20,24};
    static const uint8_t tracks[] = {0x10,0x15,0x16,0x10,0x15,0x16,19,0};
    static const int16_t level_values[] = {0,99,100,101,150,199,200,201,-1,INT16_MAX,INT16_MIN};
    static const int32_t masks[] = {127,15,31,63};
    static const uint8_t flag_bits[] = {0,0,4,8,0xc,0};
    static const int32_t speed_scales[] = {1,1,2,2,3,4,1,2,-1,300};
    static const int32_t shifts[] = {0,0,1,1,2,0,1,3,26,31,32,-1};
    static const int16_t yaw_edges[] = {-500,-499,-300,-299,-1,0,-700,-701,-699};
    static WallWorld w;
    for (unsigned n = 0; n < 3000; ++n) {
        geometry_prepare(); memset(game, 0x7b, sizeof *game);
        const bool wide = n % 16 == 13;
        wall_cameras_draw(&w, n);
        w.mode = wall_modes[game_random() % 8];
        wall_damage_draw(&w, n);
        w.flags.height_gate = (uint8_t)(game_random() % 2 ? 0 : 1 + game_random() % 255);
        wall_debris_draw(&w, n, masks);
        wall_racers_draw(&w, n, wide);
        const bool exact = n % 4 == 3 && n % 9 != 0, ramp = exact && n % 8 == 7;
        const bool backward = exact && n % 5 == 2, still = exact && !ramp && !backward && n % 3 == 0;
        WallStrip strip;
        strip.orientation = still ? (unsigned[]){0,1}[game_random() % 2]
                          : exact ? (unsigned[]){0,1,4}[game_random() % 3] : game_random() % 5;
        strip.sign = game_random() % 2 ? -1 : 1;
        strip.width = (int32_t[]){400,1000}[game_random() % 2];
        strip.height = (int32_t[]){300,1500}[game_random() % 2];
        for (unsigned a = 0; a < 3; ++a) strip.base[a] = (int32_t)(game_random() % 20001) - 10000;
        wall_strip_points(&strip);
        wall_strip_faces(&strip, n % 9 == 0);
        const unsigned slot = game_random() % 15;
        const uint8_t track = ramp ? (game_random() % 2 ? 0x10 : 0x16) : tracks[game_random() % 8];
        int16_t levels[2];
        for (unsigned i = 0; i < 2; ++i) levels[i] = level_values[game_random() % 11];
        const int32_t speed_scale = exact && !ramp && !still && game_random() % 2 ? 0
                                                                                 : speed_scales[game_random() % 10];
        const int32_t physics_shift = shifts[game_random() % 12];
        const uint8_t strong = (uint8_t)(game_random() % 2 ? 0 : 1 + game_random() % 255);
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
                section->pos[a] = (int32_t)((uint32_t)strip.base[a] + (uint32_t)hazard_coordinate(false, 4000));
            game->faces[section->face + (int16_t)(game_random() % 8)].flags |= 1;
        }
        ring[game_random() % 8].branch = NULL;
        const unsigned at = game_random() % 8;
        game->circuit = (Circuit){32, 64, 8, game->points, game->faces, ring, 0, 0, {0}};
        Ship *ship = &game->ships[slot];
        ship->section = &ring[at];
        const int32_t q = (int32_t)(game_random() % 15);
        const int32_t u = (int32_t)(game_random() % (uint32_t)(strip.width * 3 / 2)) - strip.width / 4;
        const int32_t v = (int32_t)(game_random() % (uint32_t)(strip.height * 3 / 2)) - strip.height / 4;
        const int32_t depth = ramp ? ramp_dists[game_random() % 6]
                            : still ? still_dists[game_random() % 6]
                            : exact ? exact_dists[game_random() % 13]
                            : game_random() % 4 ? (int32_t)(game_random() % 801) - 500
                                                : (int32_t)(game_random() % 2001) - 500;
        ship->pos = wall_strip_at(&strip, q, u, v, depth, (int32_t)game_random());
        Section *own = ship->section, *next = own->next;
        const bool dir_zero = exact && (still || (backward ? game_random() % 2
                                                           : speed_scale == 0 || game_random() % 2));
        if (dir_zero) memset(ship->dir, 0, sizeof ship->dir);
        if (still) memset(&ship->vel, 0, sizeof ship->vel);
        if (exact) {
            w.arrays[2][ship->ship_index] = wreck_edges[game_random() % 8];
            if (depth >= 599 && depth <= 601 && game_random() % 2) w.arrays[2][ship->ship_index] = -1;
            if (depth <= 31 && game_random() % 2) w.arrays[2][ship->ship_index] = 33;
            if (game_random() % 4) game->racers[ship->ship_index].control_type = 0;
            if (backward) {
                ship->flags |= 0x10; own->flags |= 2; own->prev->flags &= (uint8_t)~2u;
                ship->pos = (VECTOR){own->pos[0], own->pos[1] + 999 + (int32_t)(game_random() % 3), own->pos[2],
                                     ship->pos.pad};
            } else {
                ship->flags &= ~0x10u; own->flags &= (uint8_t)~2u;
            }
        } else if (n % 5 == 2) {
            ship->pos.vy = own->pos[1] + 990 + (int32_t)(game_random() % 21);
        }
        if (n % 50 == 21) {
            const PhysicsFall *fall = &physics_falls[game_random() % 5];
            for (unsigned a = 0; a < 3; ++a) {
                own->pos[a] = strip.base[a]; next->pos[a] = strip.base[a] + fall->next[a];
            }
            ship->pos = (VECTOR){strip.base[0] + fall->pos[0], strip.base[1] + fall->pos[1],
                                 strip.base[2] + fall->pos[2], ship->pos.pad};
            ship->flags |= 0x10; own->flags &= (uint8_t)~2u;
            ++physics_fixed;
        }
        physics_exact += exact;
        const int32_t position[3] = {ship->pos.vx, ship->pos.vy, ship->pos.vz};
        if (!physics_far(position, next->pos)) next->pos[0] = position[0] + 700;
        /* Move away from the ship too: Y may be its only separated axis. */
        if (!physics_far(own->pos, next->pos))
            next->pos[1] = own->pos[1] + (position[1] > own->pos[1] ? -700 : 700);
        assert(physics_far(position, next->pos) && physics_far(own->pos, next->pos));
        if (backward && !dir_zero)
            for (unsigned a = 0; a < 3; ++a) ship->dir[a] = own->pos[a] - next->pos[a];
        ship->lateral_x = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->lateral_y = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->lateral_z = wide ? (int32_t)game_random() : (int32_t)(game_random() % 16001) - 8000;
        ship->ship_class = (int16_t)(game_random() % 3 ? game_random() % 4 : game_random() % 10);
        ship->autopilot_time_left = (int16_t)(game_random() % 3 ? 0 : game_random());
        ship->skip_ground_angles = (int16_t)(exact || game_random() % 4 ? 0 : game_random());
        ship->hover_force_coefficient = (int8_t)(still ? 0 : game_random());
        ship->lap_slot = ramp ? (int16_t)(track == 0x16 ? 0xa0 : game_random() % 2 ? 0xd0 : 0x105)
                              : physics_lap_slot(track);
        for (unsigned a = 0; a < 3; ++a) ship->angle[a] = (int16_t)game_random();
        if (game_random() % 2) ship->angle[1] = yaw_edges[game_random() % 9];
        if (ramp) ship->angle[1] = yaw_edges[game_random() % 6];
        for (;;) {
            const bool loose = n % 6 == 5;
            ship->left_airbrake = (int16_t)(loose ? game_random() : game_random() % 0x101);
            ship->right_airbrake = (int16_t)(loose ? game_random() : game_random() % 0x101);
            ship->ground_response_divisor = (int16_t)(loose ? game_random() : 20 + game_random() % 300);
            ship->base_drag_divisor = (int16_t)(loose ? game_random() : 100 + game_random() % 1000);
            ship->mass = (int16_t)(n % 7 == 3 ? game_random() : 140);
            const int16_t brakes = (int16_t)(ship->left_airbrake + ship->right_airbrake);
            const int32_t response = ship->ground_response_divisor + (brakes >> 2), airborne = brakes * 4 + 20;
            const int32_t drag = (int32_t)((uint32_t)ship->base_drag_divisor * (uint32_t)(0x4a - (brakes >> 3))) >> 7;
            if (response != 0 && response != -1 && airborne != 0 && drag != 0 && drag != -1 && ship->mass != 0 &&
                ship->mass != -1)
                break;
        }
        const uint32_t ignored[2] = {game_random(), game_random()};

        wall_begin(&w, 49, n);
        TrackFace faces_before[64]; TrackPoint points_before[32]; Section ring_before[8];
        memcpy(faces_before, game->faces, sizeof faces_before); memcpy(points_before, game->points, sizeof points_before);
        memcpy(ring_before, ring, sizeof ring_before);
        (void)ignored;
        const ShipDamage damage = wall_damage(&w);
        const ShipPhysics in = {
            {{&damage, &input->cameras[input->geometry.selected[0]],
              w.two ? &input->cameras[input->geometry.selected[1]] : NULL, w.mode, &w.debris, &w.random, .substepped = false},
             &game->circuit, track, input->geometry.selected[0], levels, geometry_gte, NULL, 0},
            {game->racers, w.arrays[2], sound, spatial, &input->cameras[input->geometry.selected[0]],
             w.two ? &input->cameras[input->geometry.selected[1]] : NULL, speed_scale, physics_shift, {0}},
            .strong_pads = strong, .rescue = physics_rescue};
        const ShipDrive drive = {ship->thrust_scalar, {ship->left_airbrake, ship->right_airbrake}};
        ship_physics_step(ship, drive, &in);
        assert(w.debris.records == game->missile_debris);
        assert(!memcmp(ring, ring_before, sizeof ring_before));
        assert(!memcmp(game->faces, faces_before, sizeof faces_before));
        assert(!memcmp(game->points, points_before, sizeof points_before));
        Ship *after = &game->ships[slot];
        const Ship *was = &w.before[slot];
        assert(after->handler == NULL || after->handler == physics_rescue);
        const uint32_t words[] = {(uint32_t)after->thrust[0], (uint32_t)after->thrust[1], (uint32_t)after->thrust[2],
            (uint32_t)after->acc[0], (uint32_t)after->acc[1], (uint32_t)after->acc[2],
            (uint16_t)after->angle[0] | (uint32_t)(uint16_t)after->angle[1] << 16, (uint16_t)after->angle[2],
            (uint16_t)after->rate[1] | (uint32_t)(uint16_t)after->rate[2] << 16, (uint32_t)after->timer,
            after->handler == physics_rescue, after->active | (uint32_t)(uint8_t)after->hover_force_coefficient << 8};
        for (unsigned k = 0; k < sizeof words / sizeof *words; ++k) emit(words[k]);
        const bool off = (after->flags & 0x10) != 0, rescued = after->handler == physics_rescue;
        const uint8_t index = was->ship_index;
        const bool watched = game->racers[index].control_type == 0 && w.arrays[2][index] > 32;
        int32_t heading = 0;
        for (unsigned a = 0; a < 3; ++a)
            heading = (int32_t)((uint32_t)heading + (uint32_t)(own->next->pos[a] - own->pos[a]) * (uint32_t)after->dir[a]);
        physics_off += off; physics_jump_off += off && !(was->flags & 0x10);
        physics_rescues += rescued;
        physics_backwards += heading < 0 && after->pos.vy >= own->pos[1] + 1000 && off && (own->flags & 2) &&
                             !(own->prev->flags & 2);
        physics_replays += !(after->flags & 8) && !(own->flags & 2) && (own->prev->flags & 2);
        physics_active += watched && after->active == 1;
        physics_leftover += watched && off && !(own->flags & 2);
        assert(!(watched && off && !(own->flags & 2)) || after->active == 1);
        physics_damped += watched && after->active == 0;
        physics_lifts += !off && (track == 0x10 || track == 0x15 || track == 0x16);
        physics_settled += !off && was->skip_ground_angles != 0;
        physics_rolled += !off && !was->skip_ground_angles && w.arrays[2][index] == -1;
        physics_still += !off && !was->skip_ground_angles && w.arrays[2][index] == -1 && (physics_shift & 31) == 0;
        for (unsigned j = 0; j < 15; ++j) {
            Racer *r = &game->racers[j];
            emit(r->droid.height | (uint32_t)r->droid.state << 16);
            r->droid.height = w.racers_before[j].droid.height; r->droid.state = w.racers_before[j].droid.state;
        }
        memcpy(after->thrust, was->thrust, sizeof after->thrust); memcpy(after->acc, was->acc, sizeof after->acc);
        memcpy(after->angle, was->angle, sizeof after->angle);
        after->rate[1] = was->rate[1]; after->rate[2] = was->rate[2];
        after->timer = was->timer; after->handler = was->handler; after->active = was->active;
        after->hover_force_coefficient = was->hover_force_coefficient;
        wall_capture(&w);
        emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1] << 16);
        ++physics_calls;
        geometry_snapshot();
    }
    assert(physics_off && physics_off < physics_calls && physics_jump_off && physics_rescues && physics_backwards &&
           physics_replays && physics_active && physics_leftover && physics_damped && physics_lifts &&
           physics_settled && physics_rolled && physics_still && physics_exact && physics_fixed);
}
/* Full player-handler calls, with real physics, damage, camera selection
 * and pickup callees. Appended after the standalone physics capture. */
static unsigned player_calls, player_live, player_skipped, player_boosts, player_stalls, player_views,
    player_pickups, player_analog, player_speed_feedback;
static void player_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4] = {127,15,31,63};
    static const uint32_t steering[] = {0,4,0x80,0x20,0xa0,0x84};
    static const uint32_t pitch[] = {0,0x100,0x40,0x10,0x150};
    static const uint32_t throttle[] = {0,2,0x4000,0x4002};
    static const uint16_t speeds[] = {0,299,300,301,8874,8875,8876,65535};
    static const int16_t rates[] = {-32768,-401,-400,-1,0,1,399,400,401,32767};
    static const uint8_t analog[] = {0,1,127,128,129,199,200,201,254,255};
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare();
        *game = (GameInput){0};
        wall_cameras_draw(&w, n); wall_damage_draw(&w, n);
        w.control = (int8_t)((int32_t)(n % 6) - 2); w.mode = 2;
        w.flags.height_gate = 0;
        wall_debris_draw(&w, n, masks); wall_racers_draw(&w, n, false);
        WallStrip strip = {4,1,1000,1500,{0,0,0}};
        wall_strip_points(&strip); wall_strip_faces(&strip, false);
        Section *ring = game->ring;
        for (unsigned k = 0; k < 8; ++k) {
            ring[k] = (Section){0};
            ring[k].prev = &ring[(k + 7) % 8]; ring[k].next = &ring[(k + 1) % 8];
            ring[k].pos[0] = (int32_t)k * 2000 - 10000;
            ring[k].face = 0; ring[k].face_count = 2;
        }
        game->faces[0].flags |= 1;
        game->circuit = (Circuit){32,64,8,game->points,game->faces,ring,0,0,{0}};
        const unsigned slot = game_random() % 15;
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j];
            s->section = &ring[0]; s->last_section = &ring[7];
            s->ship_class = (int16_t)(game_random() % 10);
            s->left_airbrake = (int16_t)(game_random() % 257); s->right_airbrake = (int16_t)(game_random() % 257);
            s->mass = 140; s->base_drag_divisor = 900; s->ground_response_divisor = 100;
            s->steering_response = (int16_t)(1 + game_random() % 150); s->yaw_rate_limit = 400;
            s->skip_ground_angles = 0; s->autopilot_time_left = 0; s->hover_force_coefficient = 0;
            s->dir[0] = 0; s->dir[1] = 0; s->dir[2] = 4096;
            s->pos = (VECTOR){500,100,500,0};
            s->vel = (VECTOR){(int32_t)(game_random() % 1001) - 500,
                              (int32_t)(game_random() % 1001) - 500,
                              (int32_t)(game_random() % 1001) - 500,0};
            for (unsigned a = 0; a < 3; ++a) s->acc[a] = (int32_t)(game_random() % 4001) - 2000;
            s->flags = 0x40 | (game_random() & 0x1003du);
            s->flags_ec = game_random() & (0x30000u | 8u | 1u);
            s->handler = NULL; s->active = (uint8_t)(game_random() % 2);
            s->timer = (int32_t[]){-1,0,1,74,75,76,100}[game_random() % 7];
            s->ship_index = (uint8_t)j; s->pickup = (uint8_t)(game_random() % 16);
            game->racers[j].ship_index = (uint8_t)(game_random() % 15);
            game->racers[j].camera = NULL;
        }
        Ship *ship = &game->ships[slot];
        w.arrays[2][slot] = n % 8 ? -1 : (int32_t[]){0,32,33,100}[game_random() % 4];
        if (n % 17 == 0) ship->flags_ec |= 0x8000;
        if (n % 7 == 0) ship->flags &= ~0x40u;
        ship->speed = speeds[game_random() % 8];
        ship->rate[0] = rates[game_random() % 10];
        ship->base_max_thrust = (int16_t)(n % 9 == 0 ? game_random() : 400);
        ship->thrust_scalar = (int16_t)(n % 11 == 0 ? game_random() : game_random() % 500);
        if (n % 10 == 3) {
            ship->flags |= 0x40; ship->flags_ec &= ~0x8008u;
            w.arrays[2][slot] = -1; ship->timer = 75; ship->base_max_thrust = 400;
            ship->thrust_scalar = (int16_t)(249 + game_random() % 53);
            game->racers[slot].control_type = 0; game->racers[slot].participant_enabled = 1;
        }
        if (n % 10 == 4) {
            ship->flags |= 0x40; ship->flags_ec = 8;
            w.arrays[2][slot] = -1; ship->thrust_scalar = 0;
            ship->speed = (uint16_t)(299 + game_random() % 3);
        }
        int32_t scale = (int32_t[]){1,1,2,3,-1}[game_random() % 5];
        int32_t shift = (int32_t[]){0,1,2,3,31,32,-1}[game_random() % 7];
        const int32_t multiplier = (int32_t[]){1,3,6,-1,INT32_MIN}[game_random() % 5];
        uint8_t divisor = (uint8_t[]){0,1,2,196,255}[game_random() % 5];
        ControlState control = {0};
        control.flags = steering[game_random() % 6] | pitch[game_random() % 5] | throttle[game_random() % 4];
        if (game_random() % 2) control.flags |= 0x200;
        if (game_random() % 2) control.flags |= 0x800;
        if (game_random() % 2) control.flags |= 0x400;
        if (game_random() % 2) control.flags |= 0x40;
        control.pressed_flags = game_random() & 0xb000u;
        control.throttle_axis = analog[game_random() % 10]; control.steer_axis = analog[game_random() % 10];
        control.pitch_axis = analog[game_random() % 10];
        /* Exact speed-feedback edges for every setup row; analog snap and
         * return-to-centre edges stay visible before the final physics. */
        if (n % 12 >= 5 && n % 12 <= 7) {
            ship->flags |= 0x40; ship->flags_ec &= ~0x8008u;
            w.arrays[2][slot] = -1; ship->timer = 74;
            scale = 1; shift = 0;
            if (n % 12 == 5) {
                static const uint16_t cutoffs[] = {8875,11022,12749,14000};
                w.control = (int8_t)(n / 12 % 4);
                control.flags &= ~0x200u;
                game->racers[slot].feedback.enabled = 1;
                game->racers[slot].feedback.effect_value = 0;
                game->racers[slot].feedback.effect_priority = 0;
                ship->speed = (uint16_t)(cutoffs[(unsigned)w.control] + (int32_t)(n / 48 % 3) - 1);
            } else {
                ship->steering_response = 10; divisor = 120;
                if (n % 12 == 6) {
                    control.flags = (control.flags & ~0xa0u) | 4;
                    const bool descending = n / 12 % 2 != 0;
                    ship->rate[0] = descending ? 20 : -10;
                    control.steer_axis = descending ? 127 : 128;
                } else {
                    control.flags &= ~0xa4u;
                    ship->rate[0] = 20;
                }
            }
        }
        const ControlState control_before = control;
        int32_t random = (int32_t)(game_random() | 1u);
        uint8_t reserved = (uint8_t)(game_random() % 2), type8 = (uint8_t)(game_random() % 2);
        const uint8_t redraw = (uint8_t)(game_random() % 2);
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = (int32_t)(1 + game_random() % 40);
        for (unsigned k = 0; k < 31; ++k) {
            game->weapons[k] = (CallbackRecord){0};
            game->weapons[k].active = (int16_t)(game_random() % 2);
            game->weapons[k].ship_index = (uint8_t)(game_random() % 15);
            game->weapons[k].kind = (uint8_t)(game_random() % 16);
            game->weapons[k].kind_data[0] = game_random() % 15;
        }
        const int32_t blend = (int32_t)(game_random() % 2);
        const unsigned hook = game_random() % 3;
        game->racers[slot].f39c = hook == 0 ? damage_other : hook == 1 ? handler0 : handler1;
        const int32_t viewed = (int32_t)slot;
        int16_t levels[2] = {0,0};
        const uint8_t strong = (uint8_t)(game_random() % 2);
        const uint32_t weapon_pool = GAME_WEAPONS;
        const bool live = w.arrays[2][slot] == -1 && !(ship->flags_ec & 0x8000);
        wall_begin(&w, 50, n);
        (void)weapon_pool;
        const ShipDamage damage = wall_damage(&w);
        const ShipPhysics physics = {
            {{&damage, &input->cameras[input->geometry.selected[0]], w.two ? &input->cameras[input->geometry.selected[1]] : NULL,
              w.mode, &w.debris, &w.random, .substepped = false}, &game->circuit, 0, viewed, levels, geometry_gte, NULL, 0},
            {game->racers,w.arrays[2],sound,spatial,&input->cameras[input->geometry.selected[0]],
             w.two ? &input->cameras[input->geometry.selected[1]] : NULL,scale,shift,{0}},
            .strong_pads = strong, .rescue = physics_rescue};
        const ShipDrain drain = {.targeted = game->targeted};
        const ShipWeapons weapons = {.records=game->weapons,.ships=game->ships,.racers=game->racers,.durations=durations,
                                     .sound=sound,.spatial=spatial,.viewed=viewed,.drain=&drain};
        const ShipPickupButtons pickups = {{&weapons,&type8,install_autopilot_hook},&random,&reserved,w.two,redraw};
        const ShipPlayerControl in = {
            .physics = &physics, .damage = &damage,
            .view = {game->racers,game->ships,blend,w.two,handler0,player_chase,handler1,player_alternate},
            .pickups = &pickups, .steering_divisor = &divisor,
            .thrust_multiplier = multiplier, .control = w.control,
        };
        ship_player_control(game->ships, (int32_t)slot, &control, &in);
        assert(!memcmp(&control, &control_before, sizeof control));
        emit(divisor); emit((uint32_t)random); emit(reserved);
        for (unsigned k = 0; k < 31; ++k) {
            CallbackRecord *record = &game->weapons[k];
            emit(hook_address(record->callback)); emit(hook_address(record->notify));
            emit((uint16_t)record->active | (uint32_t)record->ship_index << 16 | (uint32_t)record->kind << 24);
            emit(record->kind_data[0]);
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j]; const Ship *was = &w.before[j];
            const uint32_t fields[] = {(uint32_t)s->acc[0],(uint32_t)s->acc[1],(uint32_t)s->acc[2],
                (uint32_t)s->thrust[0],(uint32_t)s->thrust[1],(uint32_t)s->thrust[2],
                (uint16_t)s->angle[0],(uint16_t)s->angle[1],(uint16_t)s->angle[2],(uint16_t)s->rate[1],(uint16_t)s->rate[2],
                (uint32_t)s->timer,(uint16_t)s->ship_class,(uint16_t)s->left_airbrake,(uint16_t)s->right_airbrake,
                (uint16_t)s->autopilot_time_left,(uint16_t)s->boost,(uint16_t)s->yaw_bias,
                s->pickup | (uint32_t)s->last_rolled_pickup << 8 | (uint32_t)s->pickup_trigger_down_held << 16,
                s->active | (uint32_t)(uint8_t)s->hover_force_coefficient << 8,
                s->handler == physics_rescue ? 0x800ef810u : s->handler == install_autopilot_hook ? 0x800e2d00u : 0};
            assert(s->handler == NULL || s->handler == physics_rescue || s->handler == install_autopilot_hook);
            for (unsigned k = 0; k < sizeof fields / sizeof *fields; ++k) emit(fields[k]);
            if (j == slot) {
                player_boosts += s->ship_class == 8 && was->timer == 75;
                player_stalls += w.arrays[2][j] == 100 && w.wrecks_before[j] == -1;
                player_pickups += s->pickup != was->pickup;
                player_speed_feedback += game->racers[j].feedback.effect_payload == 0xcc;
            }
            memcpy(s->acc,was->acc,sizeof s->acc); memcpy(s->thrust,was->thrust,sizeof s->thrust);
            memcpy(s->angle,was->angle,sizeof s->angle); s->rate[1]=was->rate[1]; s->rate[2]=was->rate[2];
            s->timer=was->timer; s->ship_class=was->ship_class; s->left_airbrake=was->left_airbrake;
            s->right_airbrake=was->right_airbrake; s->autopilot_time_left=was->autopilot_time_left; s->boost=was->boost;
            s->yaw_bias=was->yaw_bias; s->pickup=was->pickup;
            s->last_rolled_pickup = was->last_rolled_pickup;
            s->pickup_trigger_down_held = was->pickup_trigger_down_held;
            s->active=was->active; s->hover_force_coefficient=was->hover_force_coefficient; s->handler=was->handler;
            Racer *r = &game->racers[j];
            const uint32_t camera_hook = r->f39c == damage_other ? 0 : r->f39c == handler0 ? 0x800e9510u : r->f39c == handler1 ? 0x800ea760u
                : r->f39c == player_chase ? 0x800e8e14u : r->f39c == player_alternate ? 0x800e913cu
                : r->f39c == damage_chase ? 0x800ea0c8u : (uint32_t)(uintptr_t)r->f39c;
            emit(camera_hook); emit(r->droid.height | (uint32_t)r->droid.state << 16); emit(game->targeted[j]);
            player_views += camera_hook == 0x800e8e14u || camera_hook == 0x800e913cu;
            r->f39c=damage_other; w.racers_before[j].f39c=damage_other;
            r->droid.height=w.racers_before[j].droid.height; r->droid.state=w.racers_before[j].droid.state;
        }
        wall_capture(&w);
        emit((uint16_t)levels[0] | (uint32_t)(uint16_t)levels[1] << 16);
        player_calls++; player_live += live; player_skipped += !live;
        player_analog += live && (control.flags & 4) != 0;
        geometry_snapshot();
    }
    printf("player handler: %u calls (%u live, %u other/skipped, %u boosts, %u stalls, %u camera selections, %u pickup changes, %u analog steering, %u speed feedback)\n",
           player_calls,player_live,player_skipped,player_boosts,player_stalls,player_views,player_pickups,player_analog,player_speed_feedback);
    assert(player_live && player_skipped && player_boosts && player_stalls && player_views && player_pickups && player_analog && player_speed_feedback);
}

static void ai_player_hook(void) { abort(); } /* Stored/compared only. */
static unsigned ai_calls, ai_airborne, ai_fires, ai_views, ai_expiries, ai_branches;
static void ai_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4] = {127,15,31,63};
    static const int16_t distances[] = {-81,-80,-79,-41,-40,-21,-20,-9,-8,0,12,13,20,21,40,41,80,81,83,84};
    static const int16_t timers[] = {0,0,0,1,2,99,100,101,102,250,-1,32767};
    static const int16_t rates[] = {-32768,-2049,-2048,-401,-1,0,1,400,2048,2049,32767};
    for (unsigned n = 0; n < 2400; ++n) {
        geometry_prepare(); *game = (GameInput){0};
        wall_cameras_draw(&w,n); wall_damage_draw(&w,n);
        w.control = (int8_t)(n % 4); w.mode = 2;
        wall_debris_draw(&w,n,masks); wall_racers_draw(&w,n,false);
        WallStrip strip = {4,1,1000,1500,{0,0,0}};
        wall_strip_points(&strip); wall_strip_faces(&strip,false);
        game->faces[0].flags = 1 | (game_random() & 0x20u);
        game->faces[1].flags = game_random() & 0x20u;
        Section *ring = game->ring;
        SpeedClass speed_class = {0};
        speed_class.route = (uint16_t)(game_random() % 2);
        for (unsigned k = 0; k < 4; ++k) {
            speed_class.cap[k] = (uint8_t)game_random(); speed_class.grip[k] = (uint8_t)game_random();
        }
        for (unsigned k = 0; k < 8; ++k) {
            ring[k] = (Section){0};
            ring[k].prev = &ring[(k+7)%8]; ring[k].next = &ring[(k+1)%8];
            ring[k].pos[0] = (int32_t)k * 2000 - 10000;
            ring[k].face_count = 2; ring[k].flags = (uint16_t)(game_random() & 0x22u);
            ring[k].route = (uint16_t)(game_random() % 2);
        }
        if (n % 3 != 2) {
            /* Keep the extended lookahead away from its own section. A
             * self-return makes the original take break 7 (zero direction). */
            ring[n % 3 == 0 ? 3 : 2].branch = &ring[5]; ring[5].flags |= 8;
        }
        game->circuit = (Circuit){32,64,8,game->points,game->faces,ring,0,0,{0}};
        const unsigned slot = game_random() % 15;
        int16_t entrants[15];
        uint8_t entrant_count = (uint8_t)(1 + game_random() % 15);
        for (unsigned j = 0; j < 15; ++j) {
            entrants[j] = (int16_t)((j + n) % 15);
            game->order[j].ship_index = (int16_t)((j + n / 15) % 15);
            game->laps[j].pos = (int16_t)(game_random() % 200);
            Ship *s = &game->ships[j];
            s->section = &ring[0]; s->last_section = n % 2 ? &ring[7] : &ring[0];
            s->lap_slot = (int16_t)j; s->ship_index = (uint8_t)j;
            s->flags = 0x40 | (game_random() & 0x1601cu);
            s->flags_ec = game_random() & 0x3a060u;
            s->pos = (VECTOR){500+(int32_t)(game_random()%1001)-500,(int32_t)(game_random()%701)-350,500+(int32_t)(game_random()%501),0};
            s->vel = (VECTOR){(int32_t)(game_random()%1001)-500,(int32_t)(game_random()%1001)-500,(int32_t)(game_random()%1001)-500,0};
            for (unsigned a = 0; a < 3; ++a) {
                s->acc[a] = (int32_t)game_random(); s->angle[a] = (int16_t)game_random();
                s->rate[a] = rates[game_random()%11]; s->dir[a] = (int32_t)(game_random()%8193)-4096;
            }
            s->speed = (uint16_t)game_random(); s->speed_cap = (uint16_t)game_random();
            s->speed_add = (uint16_t)(game_random()%500); s->boost = (int16_t)(game_random()%5-1);
            s->timer = (int32_t)game_random(); s->yaw_bias = (int16_t)game_random();
            s->yaw_rate_limit = (int16_t)(1+game_random()%32767);
            s->track_lateral_offset_bytes[0] = (uint8_t)game_random(); s->track_lateral_offset_bytes[1] = (uint8_t)game_random();
            s->update_displacement = (int16_t)(game_random()%1000); s->autopilot_time_left = timers[game_random()%12];
            s->ai_jump_timer = (int16_t)(game_random()%40-2); s->hover_force_coefficient = (int8_t)game_random();
            s->pickup = (uint8_t[]){0,5,6,7,11,13}[game_random()%6];
            s->target[0] = (int8_t)game_random(); s->target[1] = (int8_t)game_random();
            s->lap_number = (int8_t)(game_random()%8-1);
            game->racers[j].place = (uint8_t)(game_random()%16);
            game->racers[j].ship_index = (uint8_t)(game_random()%15); game->racers[j].camera = NULL;
        }
        if (n%8 == 2) { entrants[0] = (int16_t)((slot+1)%15); entrant_count = 1; }
        game->racers[(unsigned)entrants[0]].control_type = 0;
        int32_t lead = 99;
        for (unsigned k = 0; k < entrant_count; ++k) {
            const int32_t e = entrants[k];
            if (game->racers[e].control_type == 0 && game->racers[e].place < lead) lead = e;
        }
        assert(lead >= 0 && lead < 15);
        game->laps[lead].pos = 100;
        if (slot != (unsigned)lead) game->laps[slot].pos = (int16_t)(100 + distances[n%20]);
        Ship *ship = &game->ships[slot];
        const int32_t scale = (int32_t[]){0,1,1,2,3,-1,65536}[game_random()%7];
        const int32_t shift = (int32_t[]){0,1,2,3,31,32,-1,INT32_MAX,INT32_MIN}[game_random()%9];
        const uint16_t speed = (uint16_t)(n%4);
        const uint8_t triple = (uint8_t)(game_random()%2), strong = (uint8_t)(game_random()%2);
        const uint8_t finish_lap = (uint8_t)(game_random()%8);
        const int32_t split_disabled = (int32_t)(game_random()%2);
        const int16_t section_count = 200, order_count = (int16_t)(1+game_random()%15);
        int32_t wander[15];
        for (unsigned j = 0; j < 15; ++j) wander[j] = (int32_t)(game_random()%257)-128;
        const int32_t random_a = (int32_t)game_random(), random_b = (int32_t)game_random();
        ControlState control = {0}; control.flags = game_random() & 0x8000u;
        control.pressed_flags = game_random() & 0x9000u;
        if (n%8 == 0) { ship->autopilot_time_left = 1; ship->rate[0] = 0; }
        if (n%8 == 1) { ship->autopilot_time_left = 101; game->racers[slot].control_type = 0; game->racers[slot].participant_enabled = 1; }
        if (n%8 == 2) {
            static const int16_t fire_distance[8] = {-60,-60,-30,15,15,15,30,60};
            static const uint8_t pickup[8] = {13,7,13,6,6,5,11,5};
            static const uint32_t profile[8] = {0x20,0x40,0x40,0x20,0x40,0,0,0};
            const unsigned choice = (n/8)%8;
            ship->autopilot_time_left = 0; ship->boost = 0; ship->flags &= ~0x4010u;
            ship->flags_ec = (ship->flags_ec & ~0x20060u) | profile[choice];
            ship->pickup = pickup[choice]; game->ships[lead].flags_ec &= ~0x18000u;
            game->laps[slot].pos = (int16_t)(100+fire_distance[choice]);
        }
        if (n%8 == 3) {
            ship->autopilot_time_left = 250; control.flags = 0; control.pressed_flags = 0x1000;
            ship->flags = (ship->flags & ~0x10000u) | 4;
            game->racers[slot].ship_index = (uint8_t)slot;
            game->racers[slot].control_type = 0; game->racers[slot].participant_enabled = 1;
        }
        const ControlState control_before = control;
        const int32_t viewed = n%2 ? (int32_t)slot : (int32_t)((slot+1)%15);
        const int32_t blend = n%8 == 3 ? 0 : (int32_t)(game_random()%2);
        const unsigned hook = n%8 == 3 ? 2 : game_random()%3;
        game->racers[slot].f39c = hook == 0 ? damage_other : hook == 1 ? handler0 : handler1;
        int32_t durations[13];
        for (unsigned k = 0; k < 13; ++k) durations[k] = (int32_t)(1+game_random()%40);
        const uint8_t type8 = (uint8_t)(game_random()%2);
        for (unsigned k = 0; k < 31; ++k) {
            game->weapons[k] = (CallbackRecord){0};
            game->weapons[k].active = (int16_t)(game_random()%2);
            game->weapons[k].ship_index = (uint8_t)(game_random()%15);
            game->weapons[k].kind = (uint8_t)(game_random()%16);
        }
        wall_begin(&w,51,n);
        const ShipWeapons weapons = {.records=game->weapons,.ships=game->ships,.racers=game->racers,.durations=durations,
                                     .sound=sound,.spatial=spatial,.viewed=viewed};
        const ShipPickupInstall pickups = {&weapons,&type8,install_autopilot_hook};
        const ShipAvoidance avoidance = {&game->circuit,game->racers,wander,random_a,random_b, .step = {0}};
        const ShipAiControl in = {&avoidance,&pickups,
            {game->racers,game->ships,blend,w.two,handler0,player_chase,handler1,player_alternate},
            game->laps,game->order,entrants,w.arrays[1],&speed_class,geometry_gte,ai_player_hook,
            scale,shift,split_disabled,viewed,section_count,order_count,speed,entrant_count,triple,strong,finish_lap, .step = {0}};
        ship_ai_control(game->ships,(int32_t)slot,&control,&in);
        assert(!memcmp(&control,&control_before,sizeof control));
        for (unsigned j = 0; j < 15; ++j) emit((uint32_t)wander[j]);
        for (unsigned k = 0; k < 31; ++k) {
            CallbackRecord *record = &game->weapons[k];
            emit(hook_address(record->callback)); emit(hook_address(record->notify));
            emit((uint16_t)record->active | (uint32_t)record->ship_index << 16 | (uint32_t)record->kind << 24);
            emit(record->kind_data[0]);
        }
        for (unsigned j = 0; j < 15; ++j) {
            Ship *s = &game->ships[j]; const Ship *was = &w.before[j];
            const uint32_t fields[] = {(uint32_t)s->acc[0],(uint32_t)s->acc[1],(uint32_t)s->acc[2],
                (uint32_t)s->thrust[0],(uint32_t)s->thrust[1],(uint32_t)s->thrust[2],
                (uint16_t)s->angle[0],(uint16_t)s->angle[1],(uint16_t)s->angle[2],(uint16_t)s->rate[1],(uint16_t)s->rate[2],
                (uint32_t)s->timer,(uint16_t)s->ship_class,(uint16_t)s->left_airbrake,(uint16_t)s->right_airbrake,
                (uint16_t)s->autopilot_time_left,(uint16_t)s->boost,(uint16_t)s->yaw_bias,
                s->pickup | (uint32_t)s->last_rolled_pickup << 8 | (uint32_t)s->pickup_trigger_down_held << 16,
                s->active | (uint32_t)(uint8_t)s->hover_force_coefficient << 8,
                s->handler == ai_player_hook ? 0x80119d50u : 0};
            assert(s->handler == NULL || s->handler == ai_player_hook);
            for (unsigned k = 0; k < sizeof fields / sizeof *fields; ++k) emit(fields[k]);
            int16_t lateral; memcpy(&lateral,s->track_lateral_offset_bytes,sizeof lateral);
            emit((uint16_t)lateral); emit((uint16_t)s->ai_jump_timer);
            emit((uint8_t)s->target[0] | (uint32_t)(uint8_t)s->target[1] << 8);
            if (j == slot) {
                ai_fires += s->pickup != was->pickup;
                ai_expiries += s->handler == ai_player_hook;
                ai_branches += ((s->flags ^ was->flags) & 0x2000) != 0;
            }
            memcpy(s->track_lateral_offset_bytes,was->track_lateral_offset_bytes,sizeof s->track_lateral_offset_bytes);
            s->ai_jump_timer=was->ai_jump_timer; memcpy(s->target,was->target,sizeof s->target);
            memcpy(s->acc,was->acc,sizeof s->acc); memcpy(s->thrust,was->thrust,sizeof s->thrust);
            memcpy(s->angle,was->angle,sizeof s->angle); s->rate[1]=was->rate[1]; s->rate[2]=was->rate[2];
            s->timer=was->timer; s->ship_class=was->ship_class; s->left_airbrake=was->left_airbrake;
            s->right_airbrake=was->right_airbrake; s->autopilot_time_left=was->autopilot_time_left; s->boost=was->boost;
            s->yaw_bias=was->yaw_bias; s->pickup=was->pickup;
            s->last_rolled_pickup = was->last_rolled_pickup;
            s->pickup_trigger_down_held = was->pickup_trigger_down_held;
            s->active=was->active; s->hover_force_coefficient=was->hover_force_coefficient; s->handler=was->handler;
            Racer *r = &game->racers[j];
            const uint32_t camera_hook = r->f39c == damage_other ? 0 : r->f39c == handler0 ? 0x800e9510u : r->f39c == handler1 ? 0x800ea760u
                : r->f39c == player_chase ? 0x800e8e14u : r->f39c == player_alternate ? 0x800e913cu
                : r->f39c == damage_chase ? 0x800ea0c8u : (uint32_t)(uintptr_t)r->f39c;
            emit(camera_hook); emit(r->droid.height | (uint32_t)r->droid.state << 16); emit(game->targeted[j]);
            ai_views += camera_hook == 0x800e8e14u || camera_hook == 0x800e913cu;
            r->f39c=damage_other; w.racers_before[j].f39c=damage_other;
            r->droid.height=w.racers_before[j].droid.height; r->droid.state=w.racers_before[j].droid.state;
        }
        wall_capture(&w);
        ai_calls++; ai_airborne += (w.before[slot].flags & 0x10) != 0;
        geometry_snapshot();
    }
    printf("AI handler: %u calls (%u airborne, %u pickup changes, %u camera selections, %u player returns, %u branch changes)\n",
           ai_calls,ai_airborne,ai_fires,ai_views,ai_expiries,ai_branches);
    assert(ai_airborne && ai_fires && ai_views && ai_expiries && ai_branches);
}

static unsigned start_calls, start_skips, start_seeds, start_player, start_ai, start_views, start_feedback;
static void start_cases(void)
{
    static WallWorld w;
    static const int32_t masks[4]={127,15,31,63};
    static const int32_t timers[]={INT32_MIN,-1,0,1,75,331,332,333,INT32_MAX};
    static const int32_t scales[]={0,1,2,3,-1,INT32_MIN,INT32_MAX,65536};
    static const int16_t angles[]={INT16_MIN,-64,-63,-62,-1,0,1,INT16_MAX};
    for (unsigned n=0;n<3000;++n) {
        geometry_prepare(); *game=(GameInput){0};
        wall_cameras_draw(&w,n); wall_damage_draw(&w,n); wall_debris_draw(&w,n,masks); wall_racers_draw(&w,n,false);
        const unsigned slot=game_random()%15, viewed=game_random()%15;
        const int32_t scale=scales[game_random()%8], shift=(int32_t[]){0,1,2,3,31,32,-1}[game_random()%7];
        const int32_t blend=(int32_t)(game_random()%3);
        int32_t wander[15],countdown=(int32_t)game_random(),launch=(int32_t)game_random();
        int8_t started=(int8_t)game_random();
        for (unsigned j=0;j<15;++j) wander[j]=(int32_t)game_random();
        for (unsigned j=0;j<15;++j) {
            game->ships[j].ship_index=(uint8_t)(game_random()%15);
            game->racers[j].ship_index=(uint8_t)(game_random()%15);
            game->ships[j].flags_ec &= ~0x8000u;
        }
        Ship *ship=&game->ships[slot];
        ship->timer=timers[game_random()%9]; ship->phase0=(int32_t)game_random();
        ship->pos.vy=(int32_t)game_random(); ship->angle[1]=angles[game_random()%8];
        ship->left_airbrake=(int16_t)game_random(); ship->right_airbrake=(int16_t)game_random();
        ship->thrust_scalar=(int16_t)game_random(); ship->base_max_thrust=(int16_t)game_random();
        if (n%10==0) game->ships[viewed].flags_ec |= 0x8000;
        ControlState control={0}; control.flags=game_random() & 0x4c02u;
        control.pressed_flags=game_random() & 0x1000u; control.throttle_axis=(uint8_t)game_random();
        if (n%16==0) {
            game->ships[viewed].flags_ec &= ~0x8000u;
            ship->base_max_thrust=400; ship->thrust_scalar=250;
            control.flags=2; control.throttle_axis=131;
            game->racers[slot].control_type=0; game->racers[slot].participant_enabled=1;
        }
        if (n%16==1) {
            game->ships[viewed].flags_ec &= ~0x8000u;
            ship->base_max_thrust=-200; ship->thrust_scalar=-255;
            control.flags=2; control.throttle_axis=205;
        }
        const ControlState control_before=control;
        wall_begin(&w,53,n); emit(slot); emit(viewed);
        const bool skipped=(w.before[viewed].flags_ec & 0x8000)!=0;
        const ShipStartControl in = {
            .view = {game->racers,game->ships,blend,w.two,handler0,player_chase,handler1,player_alternate},
            .wander = wander, .countdown = &countdown, .launch = &launch, .started = &started,
            .viewed = (int32_t)viewed, .speed_scale = scale, .physics_shift = shift,
        };
        ship_start_control(game->ships,(int32_t)slot,&control,&in);
        assert(!memcmp(&control,&control_before,sizeof control));
        for (unsigned j=0;j<15;++j) emit((uint32_t)wander[j]);
        emit((uint32_t)countdown); emit((uint32_t)launch); emit((uint8_t)started);
        for (unsigned j=0;j<15;++j) {
            Ship *s=&game->ships[j]; const Ship *was=&w.before[j];
            assert(s->handler==NULL || s->handler==ship_player_control || s->handler==ship_ai_control);
            const uint32_t handler=s->handler==NULL ? 0 : s->handler==ship_player_control ? 0x80119d50u : 0x800e2d00u;
            assert(!handler || handler==0x80119d50u || handler==0x800e2d00u);
            emit(handler); emit((uint32_t)s->timer); emit((uint32_t)s->phase0);
            emit((uint16_t)s->angle[1]); emit((uint16_t)s->left_airbrake); emit((uint16_t)s->right_airbrake);
            start_player+=handler==0x80119d50u; start_ai+=handler==0x800e2d00u;
            s->handler=was->handler; s->timer=was->timer; s->phase0=was->phase0;
            s->angle[1]=was->angle[1]; s->left_airbrake=was->left_airbrake; s->right_airbrake=was->right_airbrake;
            Racer *r=&game->racers[j];
            const uint32_t camera=r->f39c==damage_other ? 0 : r->f39c==handler0 ? 0x800e9510u : r->f39c==handler1 ? 0x800ea760u
                : r->f39c==player_chase ? 0x800e8e14u : r->f39c==player_alternate ? 0x800e913cu : 0x800ea0c8u;
            emit(camera); start_views+=camera==0x800e8e14u || camera==0x800e913cu || camera==0x800ea760u;
            start_feedback+=r->feedback.effect_payload==0xcc && w.racers_before[j].feedback.effect_payload!=0xcc;
            r->f39c=damage_other; w.racers_before[j].f39c=damage_other;
        }
        start_calls++; start_skips+=skipped; start_seeds+=!skipped && w.before[slot].timer==332;
        wall_capture(&w); geometry_snapshot();
    }
    printf("race-start handler: %u calls (%u skipped, %u phase seeds, %u player handoffs, %u AI handoffs, %u camera selections, %u feedback requests)\n",
           start_calls,start_skips,start_seeds,start_player,start_ai,start_views,start_feedback);
    assert(start_skips && start_seeds && start_player && start_ai && start_views && start_feedback);
}

static void capture_ship_physics(void)
{
    surface_contact_cases();
    wall_response_cases();
    wall_contact_cases();
    wall_collision_cases();
    projection_cases();
    physics_cases();
    player_cases();
    ai_cases();
    pair_collision_cases();
    start_cases();
    frame_cases();
}

static void report_ship_physics(void)
{
    printf("surface contact: %u calls (%u ignored, %u pushes, %u while wrecked, %u hits, %u with a second "
           "camera, %u clamped, %u from -0x3e81 under a flat normal, %u with positive y)\n", contact_calls,
           contact_ignored, contact_pushes, contact_wrecked, contact_hits, contact_second, contact_clamped,
           contact_near_clamp, contact_raised);
    report_wall_collisions();
    printf("off-track projection: %u calls (%u near the table edge, %u with a wrapped denominator, %u with "
           "random-word centres)\n", projection_calls, projection_short, projection_long, projection_wide);
    printf("physics step: %u calls (%u off the track, %u of them set by a jump face, %u rescues, %u backwards "
           "over a jump, %u replays after a jump, %u activated (%u from the caller's leftover), %u damped, "
           "%u on lift tracks, %u settled by unknown_13a, %u rolling, %u of them at shift 0, %u at exact plane "
           "distances, %u at fixed fall magnitudes)\n", physics_calls,
           physics_off, physics_jump_off, physics_rescues, physics_backwards, physics_replays, physics_active,
           physics_leftover, physics_damped, physics_lifts, physics_settled, physics_rolled, physics_still,
           physics_exact, physics_fixed);
}
