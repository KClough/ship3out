/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"
int32_t ship_effect_plane_distance(Gte *g, VECTOR point, VECTOR origin, Normal normal)
{
    uint32_t dot = ((uint32_t)point.vx - (uint32_t)origin.vx) * normal.vx +
                   ((uint32_t)point.vy - (uint32_t)origin.vy) * normal.vy +
                   ((uint32_t)point.vz - (uint32_t)origin.vz) * normal.vz;
    gte_write_data(g, 9, (uint16_t)normal.vx);
    gte_write_data(g, 10, (uint16_t)normal.vy);
    gte_write_data(g, 11, (uint16_t)normal.vz);
    gte_execute(g, 0x4aa80428);
    int32_t scale = gte_read_data(g, 25) + gte_read_data(g, 26) + gte_read_data(g, 27);
    if (!scale)
        scale = 1;
    return (int32_t)(0u - dot) / scale;
}
