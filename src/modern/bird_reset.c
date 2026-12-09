/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
void ship_bird_reset(ShipBirds *birds, int32_t index)
{
    BirdEntry *bird = &birds->entries[index];
    bird->bird_id = (u8)index;
    bird->placement_mode = 0;
    bird->active = 0;
    bird->x = bird->y = bird->z = 0;
    bird->velocity_x = bird->velocity_y = bird->velocity_z = 0;
    bird->steering_x = bird->steering_y = bird->steering_z = 0;
    bird->landing_offset_x = (ship_effect_random(birds->random) & 0x7ff) - 0x3ff;
    bird->landing_offset_y = (ship_effect_random(birds->random) & 0x7ff) - 0x3ff;
    bird->landing_offset_z = (ship_effect_random(birds->random) & 0x7ff) - 0x3ff;
    bird->wander_offset_x = (ship_effect_random(birds->random) & 0x1ff) - 0xff;
    bird->wander_offset_y = (ship_effect_random(birds->random) & 0x1ff) - 0xff;
    bird->wander_offset_z = (ship_effect_random(birds->random) & 0x1ff) - 0xff;
    bird->level_roll = 0;
    bird->angle_x = bird->angle_y = bird->angle_z = 0;
    bird->yaw_error = bird->pitch_error = bird->roll_rate = 0;
    bird->level_pitch = 0;
    bird->unknown_b8 = 0;
}
