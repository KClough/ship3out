/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "collision_vectors.h"
int32_t ship_angle_fold(int32_t angle)
{
    angle = (int32_t)((uint32_t)angle & 4095u);
    return angle >= 2049 ? angle - 4096 : angle;
}
