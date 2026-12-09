/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"
#include "gte_math.h"
void ship_effect_normalize(Gte *g, VECTOR *vector)
{
    int32_t x = vector->vx >> 6, y = vector->vy >> 6, z = vector->vz >> 6;
    int32_t magnitude = ship_square_root0(g, (uint32_t)x * x + (uint32_t)y * y + (uint32_t)z * z);
    if (!magnitude)
        magnitude = 1;
    vector->vx = (int32_t)((uint32_t)vector->vx << 6) / magnitude;
    vector->vy = (int32_t)((uint32_t)vector->vy << 6) / magnitude;
    vector->vz = (int32_t)((uint32_t)vector->vz << 6) / magnitude;
}
