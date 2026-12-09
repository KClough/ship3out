/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "weapon_missile.h"
#include "weapon_dispatch.h"
#include "camera_simulation.h"
#include "collision_vectors.h"
#include "effect_simulation.h"
#include "gte_math.h"
#include "model_instances.h"
#include <libgte.h>
#include "racer_effects.h"
#include "sound_game.h"
#include "sound_geometry.h"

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
static int32_t flagged_face(const Circuit *circuit, int32_t index)
{
    while (!(face_at(circuit, index)->flags & 1)) ++index;
    return index;
}

static VECTOR first_point(const Circuit *circuit, const TrackFace *face)
{
    if (face->point[0] < 0 || face->point[0] >= circuit->point_count) abort();
    const TrackPoint *p = &circuit->points[face->point[0]];
    return (VECTOR){p->vx, p->vy, p->vz, 0};
}

static void play(const ShipMissile *in, int16_t sample, VECTOR position, int16_t gain)
{
    const ShipDamage *damage = in->damage;
    ship_sound_position_play(damage->sound, damage->spatial, sample, 0, position, in->first, gain);
    if (in->second)
        ship_sound_position_play(damage->sound, damage->spatial, sample, 0, position, in->second, gain);
}

/* Steering error folded into -0x800..0x800 on the full word. */
static int32_t wrap_turn(int32_t angle)
{
    if (angle > 0x800) return angle - 0x1000;
    if (angle < -0x800) return angle + 0x1000;
    return angle;
}

void ship_targeted_missile_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipMissile *missile = weapons->missile;
    const ShipDamage *damage = missile->damage;
    const Circuit *circuit = missile->circuit;
    /* Phased, the steering relaxes over PAL's curve, the countdown lands at
     * the last phase, the pulse stays at phase 0, and the trail puffs every
     * step (ship_missile_smoke), its second puff half a step back. */
    const ShipMotionStep step = weapons->step;
    const bool counts = step.count <= 1 || step.phase + 1 == step.count;
    if (record->scene_slot < 0 || record->scene_slot >= 92) abort();
    SceneNodeEntry *entry = &weapons->entries[record->scene_slot];
    if (!step.phase) {
        ship_model_shade_pulse(&entry->node->list, record->active, 0);
        if (step.count > 1)
            ship_model_shade_pulse_note(&entry->node->list,
                (int16_t)((uint32_t)record->active - (uint16_t)weapons->speed_scale));
    }
    const int32_t target = (int8_t)record->target_ship;
    if (target != -1 && (target < 0 || target >= 15)) abort();
    if (target == -1 || (damage->ships[target].flags_ec & 0x8000)) {
        record->floor_distance_or_wave_steps = 0;
        ship_missile_update(record, weapons);
        return;
    }

    Ship *ship = &damage->ships[target];
    const int32_t to[3] = {sub(ship->pos.vx, record->x) >> 3, sub(ship->pos.vy, record->y) >> 3,
                           sub(ship->pos.vz, record->z) >> 3};
    const int32_t horizontal = (int32_t)ship_square_root0(missile->gte, add(mul(to[0], to[0]), mul(to[2], to[2])));
    const int32_t raw_yaw = sub((int32_t)(0u - (uint32_t)ratan2(to[0], to[2])), record->angle_x);
    const int32_t raw_pitch = sub((int32_t)(0u - (uint32_t)ratan2(to[1], horizontal)), record->angle_y);
    const int32_t yaw = wrap_turn(raw_yaw), pitch = wrap_turn(raw_pitch);
    record->section = ship_effect_walk_section(record->section,
        (VECTOR){record->x, record->y, record->z, 0}, damage->walk_mode);
    const bool steer_zero = ship_racer_type_zero(damage->racers, record->ship_index);
    const int shift = steer_zero ? 1 : 3;
    const double gain = 1.0 / (1 << shift);
    const int32_t turn_x = ship_motion_turn(step, yaw >> shift, yaw * gain, gain);
    const int32_t turn_y = ship_motion_turn(step, pitch >> shift, pitch * gain, gain);
    record->angle_x = (int16_t)ship_angle_fold((int16_t)((uint16_t)record->angle_x + (uint32_t)turn_x));
    record->angle_y = (int16_t)ship_angle_fold((int16_t)((uint16_t)record->angle_y + (uint32_t)turn_y));

    static const int32_t speeds[4] = {256, 351, 500, 600};
    if (damage->thrust_control < 0 || damage->thrust_control > 3) abort();
    const int32_t speed = mul(speeds[damage->thrust_control], weapons->speed_flag ? 3 : 1);
    const int32_t scale = mul(weapons->speed_scale, 77);
    /* Retail asks rcos for the pitch twice. */
    const int32_t sin_x = rsin(record->angle_x), cos_y = rcos(record->angle_y);
    const int32_t sin_y = rsin(record->angle_y), cos_x = rcos(record->angle_x);
    const int32_t heading[3] = {mul(-sin_x, cos_y) >> 16, -sin_y >> 4, mul(cos_x, rcos(record->angle_y)) >> 16};
    const unsigned physics = (unsigned)(missile->physics_shift + 6) & 31;
    int32_t *const velocity[3] = {&record->vel_x, &record->vel_y, &record->vel_z};
    int32_t *const position[3] = {&record->x, &record->y, &record->z};
    for (unsigned k = 0; k < 3; ++k)
        record->dir[k] = mul(mul(heading[k], scale) >> physics, speed) >> 8;
    for (unsigned k = 0; k < 3; ++k)
        *position[k] = add(*position[k], ship_weapon_flight(step, velocity[k], record->dir[k], 2));

    const int32_t floor = flagged_face(circuit, record->section->face);
    const TrackFace *face = face_at(circuit, floor);
    const int32_t dist = ship_effect_plane_distance(missile->gte, first_point(circuit, face),
        (VECTOR){record->x, record->y, record->z, 0}, face->normal);
    if (dist < 2000) {
        const int32_t rise = sub(200, dist);
        record->x = add(record->x, ship_motion_damping(step, mul(rise, face->normal.vx) >> 13, 0.5));
        record->y = add(record->y, ship_motion_damping(step, mul(rise, face->normal.vy) >> 13, 0.5));
        record->z = add(record->z, ship_motion_damping(step, mul(rise, face->normal.vz) >> 13, 0.5));
    }
    if (counts) record->active = (int16_t)((uint16_t)record->active - (uint16_t)weapons->speed_scale);

    const VECTOR at = {record->x, record->y, record->z, 0};
    const VECTOR distance = {sub(ship->pos.vx, record->x) >> 3, sub(ship->pos.vy, record->y) >> 3,
                             sub(ship->pos.vz, record->z) >> 3, 0};
    const bool own = target == record->ship_index;
    const bool hit = !own && ship_vector_magnitude(distance, missile->gte) < 100;
    if (hit) {
        if (ship->flags_ec & 0x20000) {
            record->target_ship = record->ship_index;
            record->ship_index = (uint8_t)target;
            /* A countdown still to come this update is paid ahead. */
            record->active = (int16_t)add(mul(weapons->durations[12], 5), counts ? 0 : weapons->speed_scale);
            for (unsigned k = 0; k < 3; ++k) {
                record->dir[k] = (int32_t)(0u - (uint32_t)(record->dir[k] >> 1));
                *velocity[k] = (int32_t)(0u - (uint32_t)(*velocity[k] >> 1));
            }
            record->angle_x = (int16_t)(0u - (uint16_t)record->angle_x);
            return;
        }
        if (!(ship->flags & 0x4000) && !(ship->flags_ec & 0x10000)) {
            int32_t turn;
            if (!ship_racer_type_zero(damage->racers, target)) {
                if (!ship->section) abort();
                const int32_t under = flagged_face(circuit, ship->section->face);
                const Normal normal = face_at(circuit, under + 1)->normal;
                ship->vel.vx = add(ship->vel.vx, mul(normal.vx, 2));
                ship->vel.vy = add(ship->vel.vy, mul(normal.vy, 2));
                ship->vel.vz = add(ship->vel.vz, mul(normal.vz, 2));
                ship->speed >>= 5;
                ship->rate[2] = (int16_t)add(ship->rate[2], 5000);
                turn = sub(ship_random_offset_peek(missile->random_a, missile->random_b), 0x4000);
            } else {
                ship->vel.vx = sub(ship->vel.vx, mul(ship->vel.vx, 3) >> 2);
                ship->vel.vy = sub(ship->vel.vy, mul(ship->vel.vy, 3) >> 2);
                ship->vel.vz = sub(ship->vel.vz, mul(ship->vel.vz, 3) >> 2);
                ship->rate[2] = (int16_t)add(ship->rate[2],
                    ship_random_wide_peek(missile->random_a, missile->random_b) % 250);
                turn = sub(ship_random_peek(missile->random_a, missile->random_b), 0x4000);
            }
            ship->yaw_bias = (int16_t)(turn >> 1);
        }
        ship_damage(damage, 2, target, 0);
        if (damage->energies[target] == 100) {
            ship_kill_credit(damage->racers, damage->wrecks, damage->racer_count, target, record->ship_index,
                             damage->phase, missile->scores, missile->tallies, missile->league);
        }
        record->active = -1;
        entry->reserved = 0;
        play(missile, 1, at, 6400);
        return;
    }

    const Section *section = record->section;
    for (int32_t i = 0; i < section->face_count; ++i) {
        const TrackFace *wall = face_at(circuit, section->face + i);
        const VECTOR origin = first_point(circuit, wall);
        const bool outside = ship_effect_plane_distance(missile->gte, origin, at, wall->normal) > 0;
        if (outside || (wall->flags & 1)) {
            continue;
        }
        record->active = -2;
        ship_weapon_scene_impact(weapons, record, origin, wall->normal);
        entry->reserved = 0;
        play(missile, 4, at, 8160);
        ship_bird_wake(missile->birds, section);
        return;
    }

    const int32_t trail = mul(weapons->durations[11], 5);
    if (record->active < sub(trail, 8)) {
        static const VECTOR zero = {0, 0, 0, 0};
        const uint32_t color = ship_missile_smoke(step);
        ship_effect_event_spawn(missile->events, 4, &at, &zero, &zero, color, 511, 40);
        if (record->active < sub(trail, 32)) {
            const VECTOR behind = {sub(at.vx, ship_motion_delta(step, *velocity[0] >> 1)),
                                   sub(at.vy, ship_motion_delta(step, *velocity[1] >> 1)),
                                   sub(at.vz, ship_motion_delta(step, *velocity[2] >> 1)), 0};
            ship_effect_event_spawn(missile->events, 4, &behind, &zero, &zero, color, 511, 40);
        }
    }
    ship_weapon_mine_hit(damage->sound, damage->spatial, record, weapons->records, weapons->entries,
                         missile->first, missile->second);
}
