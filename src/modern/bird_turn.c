/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "gte_math.h"
#include "ship_geometry.h"
#include <libgte.h>
void ship_bird_turn(ShipBirds *birds, BirdEntry *bird)
{
    const int32_t x = bird->steering_x, y = bird->steering_y, z = bird->steering_z;
    const int32_t horizontal = (int32_t)ship_square_root0(
        birds->gte, (int32_t)((uint32_t)x * (uint32_t)x + (uint32_t)z * (uint32_t)z));
    int32_t yaw = (int32_t)(0u - (uint32_t)ratan2(x, z) - (uint16_t)bird->angle_x);
    if ((int16_t)yaw > 0x800)
        yaw -= 0x1000;
    else if ((int16_t)yaw < -0x800)
        yaw += 0x1000;
    bird->yaw_error = (s16)yaw;
    bird->angle_x = (s16)(bird->angle_x + (bird->yaw_error >> 3));
    if (bird->level_pitch == 0) {
        const int32_t pitch = (int32_t)(0u - (uint32_t)ratan2(y, horizontal) - (uint16_t)bird->angle_y);
        bird->pitch_error = (s16)pitch;
        bird->angle_y = (s16)(bird->angle_y + ((int16_t)pitch >> 4));
    } else {
        bird->pitch_error = 0;
        bird->angle_y = 0;
    }
    if (bird->level_roll == 0) {
        const uint32_t rate = (uint16_t)bird->roll_rate + (uint32_t)ship_signed_shift(bird->yaw_error, 4);
        const uint32_t smoothed = rate - (uint32_t)((int16_t)rate >> 1);
        const uint32_t roll = (uint16_t)bird->angle_z + smoothed;
        bird->roll_rate = (s16)smoothed;
        bird->angle_z = (s16)(roll - (uint32_t)((int16_t)roll >> 3));
        return;
    }
    bird->roll_rate = 0;
    bird->angle_z = 0;
}
