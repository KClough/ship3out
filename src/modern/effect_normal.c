/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"
#include "gte_math.h"
#include "ship_abort.h"

void ship_effect_normal(Gte *g, VECTOR *out, const VECTOR *first, const VECTOR *origin,
                        const VECTOR *second)
{
    int32_t ax = (int32_t)((uint32_t)second->vx - (uint32_t)origin->vx) >> 5;
    int32_t ay = (int32_t)((uint32_t)second->vy - (uint32_t)origin->vy) >> 5;
    int32_t az = (int32_t)((uint32_t)second->vz - (uint32_t)origin->vz) >> 5;
    int32_t bx = (int32_t)((uint32_t)first->vx - (uint32_t)origin->vx) >> 5;
    int32_t by = (int32_t)((uint32_t)first->vy - (uint32_t)origin->vy) >> 5;
    int32_t bz = (int32_t)((uint32_t)first->vz - (uint32_t)origin->vz) >> 5;
    int32_t x = (uint32_t)ay * (uint32_t)bz - (uint32_t)az * (uint32_t)by;
    int32_t y = (uint32_t)az * (uint32_t)bx - (uint32_t)ax * (uint32_t)bz;
    int32_t z = (uint32_t)ax * (uint32_t)by - (uint32_t)ay * (uint32_t)bx;
    int32_t length = ship_square_root0(g, (uint32_t)x * (uint32_t)x + (uint32_t)y * (uint32_t)y +
                                              (uint32_t)z * (uint32_t)z);
    if (!length)
        abort();
    out->vx = (int32_t)((uint32_t)x << 12) / length;
    out->vy = (int32_t)((uint32_t)y << 12) / length;
    out->vz = (int32_t)((uint32_t)z << 12) / length;
}
