/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
#include "gte_state.h"
#include <libgte.h>
#include "ship_abort.h"

static int32_t sub(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }
static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t scale(int32_t value, int16_t speed) { return (int32_t)((uint32_t)value * (uint32_t)(int32_t)speed); }

static void normal(ShipBirds *birds, VECTOR *from, VECTOR *to)
{
    Gte *previous = ship_psyz_gte_bind(birds->gte);
    VectorNormal(from, to);
    ship_psyz_gte_bind(previous);
}

/* The circling point of modes 1, 3 and 5: radius 1024 around 0x50-0x58
 * shifted by 0x70-0x78; returns its delta from the bird. */
static VECTOR wander(const BirdEntry *bird)
{
    VECTOR d = {0};
    d.vx = sub(add(add(bird->home_x, rsin(bird->wander_phase) >> 2), bird->wander_offset_x), bird->x);
    d.vy = sub(add(bird->home_y, bird->wander_offset_y), bird->y);
    d.vz = sub(add(add(bird->home_z, rcos(bird->wander_phase) >> 2), bird->wander_offset_z), bird->z);
    return d;
}

static VECTOR toward_target(const BirdEntry *bird)
{
    VECTOR d = {0};
    d.vx = sub(add(bird->target_x, bird->landing_offset_x), bird->x);
    d.vy = sub(bird->target_y, bird->y);
    d.vz = sub(add(bird->target_z, bird->landing_offset_z), bird->z);
    return d;
}

void ship_bird_steer(ShipBirds *birds, BirdEntry *bird, ShipBirdRecord *record)
{
    VECTOR d, n = {0};
    if (record->mode == 0) {
        if (bird->group_id == -1) {
            d = (VECTOR){0};
            d.vx = sub(add(bird->home_x, rsin(bird->orbit_phase_or_timer) >> 1), bird->x);
            d.vy = sub(bird->home_y, bird->y);
            d.vz = sub(add(bird->home_z, rcos(bird->orbit_phase_or_timer) >> 1), bird->z);
            bird->orbit_phase_or_timer = (int16_t)((bird->orbit_phase_or_timer + 16) & 0xfff);
            normal(birds, &d, &n); /* result unused, as in the original */
            bird->heading_x = d.vx;
            bird->heading_y = d.vy;
            bird->heading_z = d.vz;
            bird->steering_x = scale(d.vx, bird->flight_speed_scale) >> 12;
            bird->steering_y = scale(d.vy, bird->flight_speed_scale) >> 12;
            bird->steering_z = scale(d.vz, bird->flight_speed_scale) >> 12;
        } else {
            if (bird->group_id < 0 || bird->group_id >= birds->count)
                abort(); /* the original reads outside the table */
            const BirdEntry *leader = &birds->entries[bird->group_id];
            if (((const ShipBirdRecord *)leader->state)->mode == 0) {
                bird->steering_x = scale(leader->heading_x, bird->flight_speed_scale) >> 12;
                bird->steering_y = scale(leader->heading_y, bird->flight_speed_scale) >> 12;
                bird->steering_z = scale(leader->heading_z, bird->flight_speed_scale) >> 12;
            }
        }
    }
    bird->level_pitch = 0;
    bird->level_roll = 0;
    switch (record->mode) {
    case 1:
        d = wander(bird);
        bird->wander_phase = (int16_t)((bird->wander_phase + 16) & 0xfff);
        bird->heading_x = bird->steering_x = d.vx;
        bird->heading_y = bird->steering_y = d.vy;
        bird->heading_z = bird->steering_z = d.vz;
        if ((ship_effect_random(birds->random) & 0xf) == 1) {
            bird->wander_offset_x = (int32_t)(ship_effect_random(birds->random) & 0x1ff) - 0xff;
            bird->wander_offset_y = (int32_t)(ship_effect_random(birds->random) & 0x1ff) - 0xff;
            bird->wander_offset_z = (int32_t)(ship_effect_random(birds->random) & 0x1ff) - 0xff;
        }
        break;
    case 2:
        d = toward_target(bird);
        normal(birds, &d, &n);
        bird->steering_x = scale(n.vx, bird->flight_speed_scale) >> 12;
        bird->steering_y = scale(n.vy, bird->flight_speed_scale) >> 12;
        bird->steering_z = scale(n.vz, bird->flight_speed_scale) >> 12;
        break;
    case 3:
        d = wander(bird);
        bird->wander_phase = (int16_t)((bird->wander_phase + 16) & 0xfff);
        normal(birds, &d, &n);
        bird->heading_x = n.vx;
        bird->heading_y = n.vy;
        bird->heading_z = n.vz;
        bird->steering_x = scale(n.vx, bird->flight_speed_scale) >> 12;
        bird->steering_y = scale(n.vy, bird->flight_speed_scale) >> 12;
        bird->steering_z = scale(n.vz, bird->flight_speed_scale) >> 12;
        break;
    case 4:
        d = toward_target(bird);
        normal(birds, &d, &n);
        bird->steering_x = scale(n.vx, bird->flight_speed_scale) >> 13;
        bird->steering_y = scale(n.vy, bird->flight_speed_scale) >> 13;
        bird->steering_z = scale(n.vz, bird->flight_speed_scale) >> 13;
        if (bird->placement_mode == 1 && (ship_effect_random(birds->random) & 0x1f) == 4) {
            bird->landing_offset_x = (int32_t)(ship_effect_random(birds->random) & 0x7ff) - 0x3ff;
            bird->landing_offset_y = (int32_t)(ship_effect_random(birds->random) & 0x7ff) - 0x3ff;
            bird->landing_offset_z = (int32_t)(ship_effect_random(birds->random) & 0x7ff) - 0x3ff;
        }
        if (bird->y < bird->target_y) {
            bird->steering_y = 0x400;
        } else if ((ship_effect_random(birds->random) & 0x1f) == 4) {
            bird->velocity_y = -0x800;
        } else {
            bird->steering_y = 0;
            bird->velocity_y = 0;
            bird->y = bird->target_y;
        }
        bird->level_pitch = 1;
        bird->level_roll = 1;
        break;
    case 5:
        d = wander(bird);
        bird->steering_x = d.vx;
        bird->steering_y = d.vy;
        bird->steering_z = d.vz;
        break;
    }
}
