/* Compare subdivided motion to the native PAL step from identical contacts. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gte_state.h"
#include "player_control.h"
#include "ship_collision.h"
#include "ship_control.h"
#include "ship_physics.h"
#include "sound_state.h"

/* Reuse a close contact with the precise probe already spent. Set the
 * contact flags to keep sound, damage and debris out of this motion test. */
static void pair_substep_cases(void)
{
    Racer racers[3] = {0};
    racers[1].control_type = racers[2].control_type = 1;
    const Ship initial[3] = {
        {.mass=90, .flags=0x80, .pos={-200,30,10,0}, .vel={16381,-75,447,0}},
        {.mass=80, .flags=0x80, .pos={180,20,90,0}, .vel={-7397,195,-300,0}},
        {.mass=70, .flags=0x80, .pos={100,15,40,0}}
    };
    Ship ships[3], pal[3];
    ShipDamage damage = {.racers=racers, .ships=ships};
    ShipWallResponse response = {.damage=&damage};
    Gte gte = {0};
    int32_t probes = 1;
    ShipCollision in = {.response=&response, .gte=&gte, .probes=&probes};
    memcpy(pal,initial,sizeof pal);
    ship_pair_collision(pal,0,1,&in);
    for (unsigned n=2; n<=8; ++n) {
        ShipContactTimes contacts = {0};
        in.contacts = &contacts;
        in.substepped = 7;
        in.frame = 0;
        in.step = (ShipMotionStep){n,n-1};
        memcpy(ships,initial,sizeof ships);
        ship_pair_collision(ships,0,1,&in);
        for (unsigned i=0; i<2; ++i) {
            assert(!memcmp(&ships[i].pos,&initial[i].pos,sizeof(VECTOR)));
            assert(!memcmp(&ships[i].vel,&pal[i].vel,sizeof(VECTOR)));
        }
        /* The same ship can still hit a different rival immediately. */
        ship_pair_collision(ships,0,2,&in);
        assert(ships[2].vel.vx != 0);
        ship_pair_collision(ships,1,2,&in);
        in.frame++;
        in.step.phase = 0;
        memcpy(ships,initial,sizeof ships);
        ship_pair_collision(ships,1,2,&in);
        assert(ships[2].vel.vx != 0); /* AI/AI still resets at the frame edge. */
        /* Change multiplier mid-cooldown. Compare fractions directly so
         * the expected boundary is independent of the simulation clock. */
        for (unsigned rate=2; rate<=8; ++rate) {
            ShipContactTimes pending = contacts;
            in.contacts = &pending;
            memcpy(ships,initial,sizeof ships);
            for (unsigned tick=0; tick<=rate; ++tick) {
                in.frame = 1 + tick/rate;
                in.step = (ShipMotionStep){rate,tick%rate};
                ship_pair_collision(ships,1,0,&in);
                if (tick*n >= (n-1)*rate) {
                    assert(ships[0].vel.vx == pal[0].vel.vx);
                    break;
                }
                assert(ships[0].vel.vx == initial[0].vel.vx);
            }
        }
    }
}

static void wall_substep_cases(Gte *gte)
{
    /* Two sections sharing a wall plane, with independent face identities. */
    TrackPoint points[] = {{0,1000,0}, {0,0,0}, {0,1000,1000}, {0,0,1000}};
    const TrackFace wall = {.point = {0,2,1,3}, .normal = {4096,0,0}};
    const TrackFace ground = {.point = {0,2,1,3}, .normal = {4096,0,0}, .flags = 1};
    TrackFace faces[] = {wall, ground, ground, wall, ground, ground};
    Section sections[] = {{.face_count = 3, .pos = {0,0,-1000}}, {.face = 3, .face_count = 3, .pos = {0,0,-1000}}};
    const Circuit circuit = {.point_count = 4, .face_count = 6, .section_count = 2,
                             .points = points, .faces = faces, .sections = sections};
    const Section section = sections[0];
    Ship ships[15] = {0};
    Racer racers[15] = {0};
    ShipSoundState sound = {0};
    ShipSoundSpatial spatial = {0};
    const ShipDamage damage = {
        .ships = ships, .racers = racers, .race_flags = &(RaceFlags){0},
        .fractions = (int32_t[15]){0}, .energies = (int32_t[15]){0}, .wrecks = (int32_t[15]){0},
        .timers5 = (int32_t[15]){0}, .timers11 = (int32_t[15]){0}, .previous = (int32_t[15]){0},
        .sound = &sound, .spatial = &spatial,
    };
    Ship *ship = damage.ships;
    ShipWallImpact impacts[2] = {0};
    int16_t levels[2] = {0};
    ShipWallContact in = {.response = {.damage = &damage, .substepped = true}, .circuit = &circuit,
                          .levels = levels, .gte = gte, .impacts = impacts};
    const VECTOR probe[] = {{100,500,500,0}, {200,500,500,0}, {-5,500,500,0}, {100,500,500,0}};
    for (unsigned n = 2; n <= 8; ++n) {
        /* Separate on the last substep, but pay the side kick only at
         * the PAL boundary. The other ship has no accumulated travel. */
        memset(impacts, 0, sizeof impacts);
        const ShipMotionStep end = {n, n - 1};
        in.now = ship_motion_time(10 * n, end);
        ship->vel = (VECTOR){-800,0,3200,0};
        ship->pos = probe[0];
        assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
        assert(ship->pos.vx == 106 && ship->vel.vx == -800 && ship->vel.vz == 3200);
        in.now = ship_motion_time(10 * n + 1, (ShipMotionStep){n, 0});
        assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
        assert(ship->vel.vx == 3296 && ship->vel.vz == 3200);
        ship->vel.vx = -800;
        for (unsigned step = 1; step < n; ++step) {
            in.now = ship_motion_time(10 * n + 1, (ShipMotionStep){n, step});
            ship->pos = probe[0];
            assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
            assert(ship->pos.vx > probe[0].vx + 5 && ship->pos.vz == probe[0].vz);
            assert(ship->vel.vx == -800);
        }
        ship->ship_index = 1;
        assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
        assert(ship->vel.vx == -800);
        ship->ship_index = 0;
        ship->vel.vx = -800;
        in.now = ship_motion_time(10 * n + 2, (ShipMotionStep){n, 0});
        ship->pos = probe[0];
        assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1);
        const int depth = 5 + 6 * (n + 1);
        assert(ship->vel.vx == -800 + (depth > 40 ? 4096 * depth / 120 : 4096));
        assert(ship->pos.vx == 106 && ship->pos.vz == 500);
    }

    /* Crossing a seam must not rearm the first face. */
    const Section other = sections[1];
    memset(impacts, 0, sizeof impacts);
    ship->vel.vx = -9000;
    assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1 && ship->vel.vx == 0);
    in.now += SHIP_MOTION_UNITS / 8;
    ship->vel.vx = -9000;
    assert(ship_wall_contact(ship, probe, &other, 1, &in) == 1 && ship->vel.vx == 0);
    in.now += SHIP_MOTION_UNITS / 8;
    ship->vel.vx = -9000;
    assert(ship_wall_contact(ship, probe, &section, 1, &in) == 1 && ship->vel.vx == -9000);

    const VECTOR nose[] = {{100,500,500,0}, {-10,500,500,0}, {15,500,500,0}, {25,500,500,0}};

    DebrisRecord records[128] = {0};
    DebrisRing debris = {.mask = 127, .records = records};
    ViewObject object = {0};
    in.response.first = &(ViewCamera){.object = &object};
    in.response.debris = &debris;
    in.response.random = &(uint32_t){0};
    in.response.mode = 2;
    /* Projected nose crossing during a slide: the side still touches,
     * but the nose is clear and the normal kick can arrest the drift. */
    const VECTOR grazing[] = {{100,500,500,0}, {3,500,500,0}, {-5,500,500,0}, {100,500,500,0}};
    memset(impacts, 0, sizeof impacts);
    in.now = 90 * SHIP_MOTION_UNITS;
    ship->vel.vx = -800;
    assert(ship_wall_contact(ship, grazing, &section, 1, &in) == 1);
    in.now += SHIP_MOTION_UNITS;
    ship->vel.vx = -4096;
    assert(ship_wall_contact(ship, grazing, &section, 1, &in) == 1);
    assert(ship->vel.vx == 0 && debris.index == 0);
    const VECTOR clear[] = {{110,500,500,0}, {13,500,500,0}, {5,500,500,0}, {110,500,500,0}};
    in.now += SHIP_MOTION_UNITS;
    ship->vel.vx = -5000;
    assert(ship_wall_contact(ship, clear, &section, 1, &in) == 0);
    assert(ship->vel.vx == -5000 && debris.index == 0);
    in.now += SHIP_MOTION_UNITS;
    assert(ship_wall_contact(ship, grazing, &section, 1, &in) == 1);
    assert(ship->vel.vx == -904 && debris.index == 0);
    memset(impacts, 0, sizeof impacts);
    /* Eight real 10-unit contacts during the next 40 ms give the same
     * second kick as one 80-unit scrape, without an 80-unit correction.
     * One velocity unit above the 128-unit boundary uses immediate hits. */
    for (unsigned step = 0; step <= 8; ++step) {
        in.now = ship_motion_time(100 + step / 8, (ShipMotionStep){8, step % 8});
        ship->pos = nose[0];
        ship->vel = (VECTOR){-8193,0,0,0};
        assert(ship_wall_contact(ship, nose, &section, 1, &in) == 1);
        assert(ship->pos.vx == 111);
        assert(ship->vel.vx == (step == 0 ? -2112 : step == 8 ? 0 : -8193));
        assert(debris.index == (step == 8 ? 16 : 8));
    }

    /* At 160 units/tick a 10-unit scrape halfway through the tick
     * charges for 90 units. Only damage varies with the contact phase. */
    const unsigned phases[] = {0, 1, 4, 7};
    const int charges[] = {50, 128, 90, 50};
    ShipDamage active = damage;
    active.racer_count = 1;
    active.wrecks[0] = -1;
    in.response.damage = &active;
    for (unsigned i = 0; i < 4; ++i) {
        memset(impacts, 0, sizeof impacts);
        *ship = (Ship){.pos = nose[0], .vel = {-10240,0,0,0}, .cls = 1};
        active.fractions[0] = 0;
        in.now = ship_motion_time(103, (ShipMotionStep){8, phases[i]});
        assert(ship_wall_contact(ship, nose, &section, 1, &in) == 1);
        assert(active.fractions[0] == charges[i] * 6);
        assert(ship->pos.vx == 111 && ship->vel.vx == -3520);
    }
    /* Beyond the end of the panel, the nose still takes the retail
     * scrape. Only a side on the panel may displace the ship. */
    VECTOR edge[] = {{100,500,900,0}, {-80,500,1300,0}, {15,500,600,0}, {25,500,600,0}};
    for (unsigned carried = 0; carried <= 1; ++carried) {
        memset(impacts, 0, sizeof impacts);
        impacts[0].separation.vx = carried * 6;
        *ship = (Ship){.pos = edge[0], .vel = {-800,0,0,0}, .cls = 1};
        active.fractions[0] = 0;
        in.now = 104 * SHIP_MOTION_UNITS;
        assert(ship_wall_contact(ship, edge, &section, 1, &in) == 1);
        assert(active.fractions[0] == (80 + (int)carried * 6) * 6);
        assert(ship->pos.vx == 100 && ship->vel.vx > 0);
        edge[2].vx = -5;
        memset(impacts, 0, sizeof impacts);
        impacts[0].separation.vx = carried * 6;
        *ship = (Ship){.pos = edge[0], .vel = {-800,0,0,0}, .cls = 1};
        assert(ship_wall_contact(ship, edge, &section, 1, &in) == 1);
        assert(ship->pos.vx == 106 && ship->pos.vz == 900);
        edge[2].vx = 15;
    }
    in.response.damage = &damage;

    Section track = section;
    track.prev = track.next = &track;
    /* A 50-unit side overlap kicks x by 1706 before retail's extra
     * (-86, 0, 53) drift. Clear the probe after one impact. Along-wall
     * travel ends at 40 ms; the normal component takes twice as long. */
    for (unsigned n = 2; n <= 8; ++n) {
        memset(impacts, 0, sizeof impacts);
        *ship = (Ship){.section = &track, .pos = probe[0], .lateral_x = 2400, .vel = {-7200,0,3392,0}};
        for (unsigned tick = 0; tick < 3; ++tick) {
            const unsigned rate = tick ? 10 - n : n;
            for (unsigned phase = 0; phase < rate; ++phase) {
                in.now = ship_motion_time(105 + tick, (ShipMotionStep){rate, phase});
                ship_wall_collision_step(ship, ground.point, &in, rate);
                ship->lateral_x = 0;
                if (!tick && !phase) assert(ship->pos.vz == 500 + 53 / (int)n);
            }
            assert(ship->pos.vx == (tick ? 65 : 108) && ship->pos.vz == 553);
        }
    }

    /* A fast side touch at depth 40 gets the shallow kick. One more
     * unit on the next probe earns exactly one tick of tangential travel,
     * with no second kick or delayed pull towards the wall. */
    const Ship slide = {.section = &track, .pos = {200,500,500,0}, .lateral_x = 240 * 16,
                        .vel = {-9000,0,4096,0}};
    for (unsigned n = 2; n <= 8; ++n) {
        memset(impacts, 0, sizeof impacts);
        *ship = slide;
        in.now = ship_motion_time(108, (ShipMotionStep){n, n - 1});
        ship_wall_collision_step(ship, ground.point, &in, n);
        assert(ship->pos.vx == 241 && ship->pos.vz == 500 && ship->vel.vx == -4904);
        ship->pos.vx = 239;
        for (unsigned j = 0; j < 2 * n; ++j) {
            in.now += SHIP_MOTION_UNITS / n;
            ship_wall_collision_step(ship, ground.point, &in, n);
            ship->lateral_x = 0;
            assert(ship->pos.vx == 241 && ship->vel.vx == -4904);
            assert(ship->pos.vz == 500 + (int)(j < n ? 64 * (j + 1) / n : 64));
        }
    }

    /* 20 + 20 isn't deep. The third probe must be real and consecutive:
     * neither a clear step, skipped update nor another panel counts. */
    Section seam = other;
    seam.prev = seam.next = &seam;
    for (unsigned gap = 0; gap < 4; ++gap) {
        memset(impacts, 0, sizeof impacts);
        *ship = slide;
        for (unsigned j = 1; j <= 4; ++j) {
            in.now = ship_motion_time(110, (ShipMotionStep){8, j});
            ship->pos.vx = j <= 2 ? 220 : 239;
            ship->section = &track;
            if (j == 3) {
                if (gap == 1) ship->pos.vx = 250;
                if (gap == 2) continue;
                if (gap == 3) ship->section = &seam;
            }
            ship_wall_collision_step(ship, ground.point, &in, 8);
            assert(ship->pos.vz == 500 + (int)(!gap && j > 2 ? (j - 2) * 8 : 0));
        }
    }

    /* Match one PAL step of longitudinal recovery, including an 8x to
     * 4x transition halfway through the response. */
    const Ship launch = {.section = &track, .pos = {502,500,500,0}, .dir = {-4096,0,0},
                         .vel = {-16384,0,0,0}, .flags = 0x20, .skip_ground_angles = 1,
                         .mass = 140, .base_drag_divisor = 500, .ground_response_divisor = 10};
    ShipPhysics physics = {.wall = in, .surface = {.racers = damage.racers, .wrecks = damage.wrecks,
                           .speed_scale = 1, .physics_shift = 0}};
    physics.wall.response.substepped = false;
    *ship = launch;
    ship_physics_step(ship, (ShipDrive){0}, &physics);
    const int32_t pal = ship->vel.vx;
    for (unsigned n = 2; n <= 8; ++n) {
        memset(impacts, 0, sizeof impacts);
        *ship = launch;
        for (unsigned i = 0; i < n; ++i) {
            physics.surface.step = (ShipMotionStep){n, i};
            physics.wall.now = ship_motion_time(110, physics.surface.step);
            ship_physics_step(ship, (ShipDrive){0}, &physics);
        }
        assert(abs(ship->vel.vx - pal) <= 8);
    }
    memset(impacts, 0, sizeof impacts);
    *ship = launch;
    for (unsigned i = 0; i < 6; ++i) {
        physics.surface.step = i < 4 ? (ShipMotionStep){8, i + 4} : (ShipMotionStep){4, i - 4};
        physics.wall.now = ship_motion_time(i < 4 ? 117 : 118, physics.surface.step);
        ship_physics_step(ship, (ShipDrive){0}, &physics);
    }
    assert(abs(ship->vel.vx - pal) <= 8);

    /* Break nose contact just before the next response. The next shallow
     * hit must not inherit the travel blocked by the previous scrape. */
    physics.surface.step = (ShipMotionStep){8, 3};
    physics.wall.now = ship_motion_time(118, physics.surface.step);
    ship->pos.vx = 1000;
    ship_physics_step(ship, (ShipDrive){0}, &physics);
    in.now = ship_motion_time(118, (ShipMotionStep){4, 2});
    ship->vel.vx = -8193;
    assert(ship_wall_contact(ship, nose, &track, 1, &in) == 1);
    assert(ship->vel.vx == -2112);
}

static void track_substep_cases(Gte *gte)
{
    TrackPoint points[] = {{0,0,1024}, {0,0,0}};
    TrackFace faces[2] = {0};
    Section sections[3] = {0};
    const Circuit circuit = {.point_count = 2, .face_count = 2, .section_count = 3,
                             .points = points, .faces = faces, .sections = sections};
    Section *track = &sections[1];
    track->prev = &sections[0];
    track->next = &sections[2];
    track->next->pos[2] = 2048;
    track->face_count = 2;
    ShipTrackMotion motion = {0};
    const ShipDamage damage = {.race_flags = &(RaceFlags){0}};
    Racer racers[15] = {0};
    ShipSoundState sound = {0};
    ShipSoundSpatial spatial = {0};
    ViewObject object = {0};
    ShipPhysics physics = {
        .wall = {.response = {.damage = &damage}, .circuit = &circuit, .gte = gte},
        .surface = {.racers = racers, .wrecks = (int32_t[15]){0}, .sound = &sound,
                    .spatial = &spatial, .first = &(ViewCamera){.object = &object},
                    .speed_scale = 2, .physics_shift = 1},
        .track_motion = &motion,
    };
    const Ship flying = {.section = track, .last_section = track, .pos = {0,-260,0,0},
                         .dir = {0,0,4096}, .vel = {0,0,20480,0}, .flags = 0x20,
                         .mass = 140, .base_drag_divisor = 500, .ground_response_divisor = 10};
    faces[0] = faces[1] = (TrackFace){.point = {0,1,1,0}, .normal = {0,-4096,0}, .flags = 1};
    Ship ships[15] = {0};
    ShipDamage driver = {.race_flags = damage.race_flags, .ships = ships, .racers = racers,
                         .wrecks = (int32_t[15]){-1}};
    ShipPhysics flat = physics;
    flat.wall.response.damage = &driver;
    flat.surface.wrecks = driver.wrecks;
    ShipPickupButtons pickups = {0};
    ShipPlayerControl player = {.physics = &flat, .damage = &driver, .control = -1, .thrust_multiplier = 1,
        .view = {.ships = ships, .racers = racers}, .pickups = &pickups};
    for (unsigned n = 1; n <= 8; ++n) {
        ships[0] = flying;
        ships[0].flags |= 0x40;
        ships[0].base_max_thrust = 1000;
        ships[0].thrust_scalar = 19;
        ControlState input = {.flags = 2};
        for (unsigned i = 0; i < n; ++i) {
            flat.surface.step = (ShipMotionStep){n,i};
            ship_player_control(ships, 0, &input, &player);
        }
        assert(ships[0].thrust_scalar == 0);
        input.throttle_axis = 2;
        for (unsigned i = 0; i < n; ++i) {
            flat.surface.step.phase = i;
            ship_player_control(ships, 0, &input, &player);
        }
        assert(ships[0].thrust_scalar == 10);
        ships[0].steering_response = 80;
        ships[0].yaw_rate_limit = 400;
        ships[0].rate[0] = 80;
        for (int dir = -1; dir <= 1; dir += 2) {
            input.flags = dir < 0 ? 0x20 : 0x80;
            for (unsigned i = 0; i < n; ++i) {
                flat.surface.step.phase = i;
                flat.steering_rate = ships[0].rate[0];
                ship_player_control(ships, 0, &input, &player);
            }
            assert(ships[0].rate[0] == dir * 80);
        }
    }

    enum { FLOOR, PAD, STRONG_PAD, REVERSE_EXIT };
    Ship coast = flying;
    ship_physics_step(&coast, (ShipDrive){0}, &physics);
    int32_t pad_push[2];
    for (int event = FLOOR; event <= REVERSE_EXIT; ++event) {
        Ship start = flying;
        const bool pad = event == PAD || event == STRONG_PAD;
        physics.strong_pads = event == STRONG_PAD;
        track->prev->flags = event == REVERSE_EXIT ? 2 : 0;
        if (event == REVERSE_EXIT) start.dir[2] = -4096;
        if (event == FLOOR) {
            start.pos.vy = 4;
            start.vel.vy = 2880;
            start.hover_force_coefficient = 30;
        }
        faces[0] = faces[1] = (TrackFace){
            .point = {0,1,1,0}, .normal = {0,-4096,0}, .flags = pad ? 0x21 : 1,
        };
        Ship pal = start;
        physics.surface.step = (ShipMotionStep){0};
        ship_physics_step(&pal, (ShipDrive){0}, &physics);
        if (pad) {
            Ship stationary = start;
            stationary.vel.vz = 0;
            ship_physics_step(&stationary, (ShipDrive){0}, &physics);
            pad_push[event - PAD] = stationary.vel.vz;
        }
        for (unsigned n = 2; n <= 8; ++n) {
            /* Enter on the last substep: the response must start now, not
             * one tick later or twice on opposite sides of phase zero. */
            Ship ship = start;
            motion = (ShipTrackMotion){0};
            Ship graze;
            for (unsigned i = 0; i < n; ++i) {
                const unsigned step = n - 1 + i;
                physics.surface.step = (ShipMotionStep){n, step % n};
                physics.wall.now = ship_motion_time(10 + step / n, physics.surface.step);
                const int32_t z = ship.pos.vz;
                ship_physics_step(&ship, (ShipDrive){0}, &physics);
                assert(ship.pos.vz > z);
                if (pad) {
                    if (!i) {
                        graze = ship;
                        const int32_t share = (pal.vel.vz - coast.vel.vz) / (int32_t)n;
                        assert(abs(ship.vel.vz - coast.vel.vz - share) <= 3);
                        assert(ship.vel.vy == pal.vel.vy);
                    } else {
                        /* Leaving after one substep must stop the push even
                         * while the same support/drive interval continues. */
                        const int32_t speed = graze.vel.vz;
                        faces[0].flags = faces[1].flags = 1;
                        ship_physics_step(&graze, (ShipDrive){0}, &physics);
                        assert(graze.vel.vz == speed);
                        faces[0].flags = faces[1].flags = 0x21;
                    }
                }
                if (!i && event == FLOOR) assert(ship.vel.vy < 0 && ship.vel.vz < start.vel.vz);
            }
            if (!pad) assert(ship.pos.vz == pal.pos.vz && ship.vel.vz == pal.vel.vz);
            assert(ship.pos.vy == pal.pos.vy && ship.vel.vy == pal.vel.vy);
            if (pad) {
                /* A full exposure earns PAL's speed, modulo integer rounding
                 * of the separately damped shares. Test the next pulse too. */
                assert(abs(ship.vel.vz - pal.vel.vz) <= 3);
                assert(graze.pos.vz < ship.pos.vz && ship.pos.vz < pal.pos.vz);
                Ship next = pal;
                physics.surface.step = (ShipMotionStep){0};
                ship_physics_step(&next, (ShipDrive){0}, &physics);
                for (unsigned i = 0; i < n; ++i) {
                    const unsigned step = n - 1 + i;
                    physics.surface.step = (ShipMotionStep){n, step % n};
                    physics.wall.now = ship_motion_time(11 + step / n, physics.surface.step);
                    ship_physics_step(&ship, (ShipDrive){0}, &physics);
                }
                assert(abs(ship.vel.vz - next.vel.vz) <= 6 && ship.vel.vy == next.vel.vy);
            }
        }
    }
    track->prev->flags = 0;
    for (int height = 1; height <= 30; ++height) {
        faces[0].flags = faces[1].flags = 0x21;
        Ship pal = flying;
        pal.pos.vy = -height;
        Ship ship = pal;
        physics.surface.step = (ShipMotionStep){0};
        ship_physics_step(&pal, (ShipDrive){0}, &physics);
        motion = (ShipTrackMotion){0};
        for (unsigned phase = 0; phase < 8; ++phase) {
            physics.surface.step = (ShipMotionStep){8, phase};
            physics.wall.now = ship_motion_time(20, physics.surface.step);
            ship_physics_step(&ship, (ShipDrive){0}, &physics);
            assert(ship.vel.vy == pal.vel.vy);
        }
    }

    /* Start a pad, floor hit or jump at 8x. Change rate at the frame
     * boundary and hit a different surface before the first timer expires. */
    for (int event = FLOOR; event <= REVERSE_EXIT; ++event) {
        Ship ship = flying;
        motion = (ShipTrackMotion){0};
        track->prev->flags = event == REVERSE_EXIT ? 2 : 0;
        faces[0].flags = faces[1].flags = event == PAD || event == STRONG_PAD ? 0x21 : 1;
        if (event == REVERSE_EXIT) ship.dir[2] = -4096;
        physics.strong_pads = event == STRONG_PAD;
        if (event == FLOOR) ship.pos.vy = 4;
        physics.surface.step = (ShipMotionStep){8, 4};
        physics.wall.now = ship_motion_time(21, physics.surface.step);
        ship_physics_step(&ship, (ShipDrive){0}, &physics);
        const int32_t speed = ship.vel.vz;
        if (event == REVERSE_EXIT) {
            assert(speed == 32768);
            ship.dir[2] = 4096;
        }
        physics.surface.step = (ShipMotionStep){4, 0};
        physics.wall.now = ship_motion_time(22, physics.surface.step);
        faces[0].flags = faces[1].flags = 1;
        Ship throttle = ship, braking = ship;
        ship_physics_step(&throttle, (ShipDrive){.thrust = 1024}, &physics);
        ship_physics_step(&braking, (ShipDrive){.brakes = {256, 256}}, &physics);
        assert(throttle.vel.vz > speed && braking.vel.vz < speed);

        faces[0].flags = faces[1].flags = 0x21;
        ship.pos.vy = 4;
        ship.vel.vy = 2880;
        ship_physics_step(&ship, (ShipDrive){0}, &physics);
        /* The active drift damps the 4x share before the landing removes
         * 1/8. A previous floor hit gates only the landing, not the pad. */
        const int32_t push = pad_push[event == STRONG_PAD];
        const int32_t boosted = speed + ship_motion_delta(physics.surface.step, push);
        if (event == FLOOR) {
            assert(ship.vel.vy == 2880 && ship.vel.vz == boosted);
        } else {
            assert(ship.vel.vy < 0 && ship.vel.vz == boosted - (boosted >> 3));
        }
        const VECTOR after = ship.vel;
        physics.surface.step.phase = 1;
        physics.wall.now = ship_motion_time(22, physics.surface.step);
        ship.pos.vy = 4;
        ship_physics_step(&ship, (ShipDrive){0}, &physics);
        assert(ship.vel.vy == after.vy);
        assert(ship.vel.vz == after.vz + ship_motion_delta(physics.surface.step, push));
    }
}

static void airbrake_substep_cases(void)
{
    for (unsigned n = 2; n <= 8; ++n) {
        Ship ship = {.right_airbrake = 256};
        uint32_t buttons = 0x800;
        int left = 0, right = 0;
        for (unsigned phase = 0; phase < n; ++phase) {
            const ShipBrakePressure p = ship_airbrakes_step(&ship, &buttons, 0, (ShipMotionStep){n, phase});
            left += p.left;
            right += p.right;
        }
        assert(ship.left_airbrake == 38 && ship.right_airbrake == 218);
        assert(abs(left - 38 * (int)n) <= (int)n && abs(right - 218 * (int)n) <= (int)n);
        buttons = 0;
        const ShipBrakePressure p = ship_airbrakes_step(&ship, &buttons, 40, (ShipMotionStep){n, 0});
        assert(p.left == 40 && ship.left_airbrake == 40);
    }
}

static void independent_pose_cases(void)
{
    const ShipMotionPose poses[] = {
        {.clock = 4, .phase = SHIP_MOTION_UNITS / 4},
        {.clock = 4, .phase = SHIP_MOTION_UNITS / 2},
        {.clock = 5},
    };
    size_t cursor = 0;
    assert(!ship_motion_pose_at(poses, 3, &cursor, 4, (ShipMotionStep){0}));
    assert(ship_motion_pose_at(poses, 3, &cursor, 4, (ShipMotionStep){3, 1}) == &poses[0]);
    assert(ship_motion_pose_at(poses, 3, &cursor, 4, (ShipMotionStep){8, 4}) == &poses[1]);
    assert(ship_motion_pose_at(poses, 3, &cursor, 4, (ShipMotionStep){8, 3}) == &poses[0]);
    assert(ship_motion_pose_at(poses, 3, &cursor, 20, (ShipMotionStep){0}) == &poses[2]);
    assert(!ship_motion_pose_at(poses, 3, &cursor, 3, (ShipMotionStep){0}));
}

int main(void)
{
    Gte gte = {0};
    Gte *previous = ship_psyz_gte_bind(&gte);
    independent_pose_cases();
    pair_substep_cases();
    wall_substep_cases(&gte);
    track_substep_cases(&gte);
    airbrake_substep_cases();
    ship_psyz_gte_bind(previous);
    puts("ship physics: PAL vs 2x-8x pairs, walls, track contacts and airbrakes passed");
    return 0;
}
