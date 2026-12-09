/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "weapon_missile.h"
#include "weapon_dispatch.h"
#include "camera_simulation.h"
#include "collision_vectors.h"
#include "effect_simulation.h"
#include "model_instances.h"
#include "racer_effects.h"
#include "sound_effects.h"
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

void ship_missile_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipMissile *in = weapons->missile;
    /* Phased, the countdown lands at the last phase, the pulse stays at
     * phase 0, and the trail puffs every step (ship_missile_smoke). */
    const ShipMotionStep step = weapons->step;
    const bool counts = step.count <= 1 || step.phase + 1 == step.count;
    const ShipDamage *damage = in->damage;
    const Circuit *circuit = in->circuit;
    record->section = ship_effect_walk_section(record->section,
        (VECTOR){record->x, record->y, record->z, 0}, damage->walk_mode);
    if (record->scene_slot < 0 || record->scene_slot >= 92) abort();
    SceneNodeEntry *entry = &weapons->entries[record->scene_slot];
    if (!step.phase) {
        ship_model_shade_pulse(&entry->node->list, record->active, 0);
        if (step.count > 1)
            ship_model_shade_pulse_note(&entry->node->list,
                (int16_t)((uint32_t)record->active - (uint16_t)weapons->speed_scale));
    }
    const int32_t floor = flagged_face(circuit, record->section->face);
    const TrackFace *face = face_at(circuit, floor);

    int32_t *const velocity[3] = {&record->vel_x, &record->vel_y, &record->vel_z};
    int32_t *const position[3] = {&record->x, &record->y, &record->z};
    for (unsigned k = 0; k < 3; ++k)
        *position[k] = add(*position[k], ship_weapon_flight(step, velocity[k], record->dir[k], 6));
    const int32_t dist = ship_effect_plane_distance(in->gte, first_point(circuit, face),
        (VECTOR){record->x, record->y, record->z, 0}, face->normal);
    if (record->floor_distance_or_wave_steps != -1) {
        const int32_t rise = sub(200, dist);
        record->x = add(record->x, ship_motion_damping(step, mul(rise, face->normal.vx) >> 13, 0.5));
        record->y = add(record->y, ship_motion_damping(step, mul(rise, face->normal.vy) >> 13, 0.5));
        record->z = add(record->z, ship_motion_damping(step, mul(rise, face->normal.vz) >> 13, 0.5));
        record->floor_distance_or_wave_steps = (int16_t)dist;
    }
    if (counts) record->active = (int16_t)((uint16_t)record->active - (uint16_t)weapons->speed_scale);

    const VECTOR at = {record->x, record->y, record->z, 0};
    for (int32_t i = 0; i < 15; ++i) {
        Ship *ship = &damage->ships[i];
        if ((ship->flags_ec & 0x8000) || i == record->ship_index) {
            continue;
        }
        const VECTOR distance = {sub(ship->pos.vx, record->x) >> 2, sub(ship->pos.vy, record->y) >> 2,
                                 sub(ship->pos.vz, record->z) >> 2, 0};
        if (ship_vector_magnitude(distance, in->gte) >= 200) {
            continue;
        }
        if (ship->flags_ec & 0x20000) {
            record->ship_index = (uint8_t)i;
            /* A countdown still to come this update is paid ahead. */
            record->active = (int16_t)add(mul(weapons->durations[11], 5), counts ? 0 : weapons->speed_scale);
            for (unsigned k = 0; k < 3; ++k) {
                record->dir[k] = (int32_t)(0u - (uint32_t)(record->dir[k] >> 1));
                *velocity[k] = (int32_t)(0u - (uint32_t)(*velocity[k] >> 1));
            }
            record->angle_x = (int16_t)(0u - (uint16_t)record->angle_x);
            return;
        }
        if (!(ship->flags & 0x4000) && !(ship->flags_ec & 0x10000)) {
            int32_t yaw;
            if (!ship_racer_type_zero(damage->racers, i)) {
                if (!ship->section) abort();
                const int32_t under = flagged_face(circuit, ship->section->face);
                const Normal normal = face_at(circuit, under + 1)->normal;
                ship->vel.vx = add(ship->vel.vx, mul(normal.vx, 2));
                ship->vel.vy = add(ship->vel.vy, mul(normal.vy, 2));
                ship->vel.vz = add(ship->vel.vz, mul(normal.vz, 2));
                ship->speed >>= 5;
                ship->rate[2] = (int16_t)add(ship->rate[2], ship_random_peek(in->random_a, in->random_b) % 250);
                yaw = sub(ship_random_offset_peek(in->random_a, in->random_b), 0x4000);
            } else {
                ship->vel.vx = sub(ship->vel.vx, mul(ship->vel.vx, 3) >> 2);
                ship->vel.vy = sub(ship->vel.vy, mul(ship->vel.vy, 3) >> 2);
                ship->vel.vz = sub(ship->vel.vz, mul(ship->vel.vz, 3) >> 2);
                ship->rate[2] = (int16_t)add(ship->rate[2], ship_random_wide_peek(in->random_a, in->random_b) % 250);
                yaw = sub(ship_random_peek(in->random_a, in->random_b), 0x4000);
            }
            ship->yaw_bias = (int16_t)(yaw >> 1);
        }
        ship_damage(damage, 1, i, 0);
        if (damage->energies[i] == 100)
            ship_kill_credit(damage->racers, damage->wrecks, damage->racer_count, i, record->ship_index,
                             damage->phase, in->scores, in->tallies, in->league);
        record->active = -1;
        record->target_ship = (uint8_t)i;
        entry->reserved = 0;
        const bool heard = ship_racer_type_zero(damage->racers, i);
        if (!heard)
            play(in, 1, at, 6400);
        else
            ship_sound_effect_play(damage->sound, damage->spatial, 1, 75, 15, 15, 256, (ShipSoundPhase){0, 0});
        return;
    }

    const Section *section = record->section;
    if (!(section->flags & 2)) {
        for (int32_t i = 0; i < section->face_count; ++i) {
            const TrackFace *wall = face_at(circuit, section->face + i);
            const VECTOR origin = first_point(circuit, wall);
            const bool outside = ship_effect_plane_distance(in->gte, origin, at, wall->normal) > 0;
            if (outside || (wall->flags & 1)) {
                continue;
            }
            const VECTOR spray = {mul(wall->normal.vx, 15) >> 9, mul(wall->normal.vy, 15) >> 9,
                                  mul(wall->normal.vz, 15) >> 9, 0};
            ship_effect_debris_spawn(in->debris, in->random, 16, &at, &spray, NULL);
            record->active = -2;
            ship_weapon_scene_impact(weapons, record, origin, wall->normal);
            entry->reserved = 0;
            play(in, 4, at, 8160);
            ship_bird_wake(in->birds, section);
            return;
        }
    }

    static const VECTOR zero = {0, 0, 0, 0};
    ship_effect_event_spawn(in->events, 4, &at, &zero, &zero, ship_missile_smoke(step), 511, 40);
    ship_weapon_mine_hit(damage->sound, damage->spatial, record, weapons->records, weapons->entries, in->first, in->second);
}
