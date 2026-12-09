/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
#include "ship_geometry.h"

static void idle(ShipBirdRecord *record, int16_t a, int16_t b, int16_t c)
{
    if (record->b == 0) {
        record->a = a;
        record->b = b;
        record->c = c;
    }
}

static void land(BirdEntry *bird, ShipBirdRecord *record, int32_t x, int32_t y, int32_t z)
{
    record->mode = 4;
    bird->velocity_x = bird->velocity_y = bird->velocity_z = 0;
    bird->steering_x = bird->steering_y = bird->steering_z = 0;
    bird->x = (int32_t)((uint32_t)x + (uint32_t)bird->landing_offset_x);
    bird->y = y;
    bird->z = (int32_t)((uint32_t)z + (uint32_t)bird->landing_offset_z);
}

static int32_t gap(int32_t a, int32_t b)
{
    return ship_abs((int32_t)((uint32_t)a - (uint32_t)b));
}

void ship_bird_mode_step(ShipBirds *birds, BirdEntry *bird, ShipBirdRecord *record)
{
    if (bird->group_id == -1 && record->mode == 0
        && (ship_effect_random(birds->random) & 0x7f) == 4) {
        record->mode = 2;
        ship_bird_signal(birds, bird->bird_id, 0, 2);
    }
    switch (record->mode) {
    case 0:
        idle(record, 31, 4, 1);
        break;
    case 1:
        idle(record, 31, 4, 1);
        if ((ship_effect_random(birds->random) & 0x3f) == 4 && bird->species == 1)
            record->mode = 2;
        break;
    case 2:
        idle(record, 31, 4, 1);
        if (bird->placement_mode == 2) {
            if (gap(bird->x, bird->target_x) < 4 && gap(bird->y, bird->target_y) < 4
                && gap(bird->z, bird->target_z) < 4)
                land(bird, record, bird->target_x, bird->target_y, bird->target_z);
        } else {
            const TrackPoint *point = &birds->circuit->points[bird->face->point[0]];
            if (gap(bird->y, point->vy) < 2 || bird->y > point->vy)
                land(bird, record, point->vx, point->vy, point->vz);
        }
        break;
    case 4:
        if ((ship_effect_random(birds->random) & 3) == 1)
            idle(record, 4, 4, 1);
        if ((ship_effect_random(birds->random) & 0x1ff) == 0) {
            record->mode = 3;
            bird->orbit_phase_or_timer = 63;
        }
        break;
    case 3:
    case 5:
        idle(record, 31, 8, 1);
        bird->orbit_phase_or_timer = (int16_t)(bird->orbit_phase_or_timer - 1);
        if (bird->orbit_phase_or_timer <= 0)
            record->mode = bird->species == 0 ? 0 : 1;
        break;
    }
}
