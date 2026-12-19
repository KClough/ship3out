/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
int32_t ship_effect_plane_distance(Gte *g, VECTOR point, VECTOR origin, Normal normal)
{
    uint32_t dot = ((uint32_t)point.vx - (uint32_t)origin.vx) * normal.vx +
                   ((uint32_t)point.vy - (uint32_t)origin.vy) * normal.vy +
                   ((uint32_t)point.vz - (uint32_t)origin.vz) * normal.vz;
    int32_t scale = gte_square_sum(g, normal.vx, normal.vy, normal.vz, 12);
    if (!scale)
        scale = 1;
    return (int32_t)(0u - dot) / scale;
}
