/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_trail_points(const ViewCamera *camera, const RacerResetEntry *record,
                              int32_t width, int32_t length, SVECTOR out[4])
{
    const int32_t base[3] = {camera->object->x, camera->object->y, camera->object->z};
    const int32_t center[3] = {record->center.vx, record->center.vy, record->center.vz};
    const int32_t a[3] = {record->axis_a.vx, record->axis_a.vy, record->axis_a.vz},
                  b[3] = {record->axis_b.vx, record->axis_b.vy, record->axis_b.vz};
    int16_t points[4][3];
    for (unsigned i = 0; i < 3; ++i) {
        int32_t side = (int32_t)((uint32_t)a[i] * (uint32_t)width) >> 12,
                tip = (int32_t)((uint32_t)b[i] * (uint32_t)length) >> 12;
        uint32_t origin = (uint16_t)base[i] + (uint32_t)(uint16_t)center[i];
        points[0][i] = origin - (uint32_t)side;
        points[1][i] = origin - (uint32_t)tip;
        points[2][i] = origin + (uint32_t)side;
        points[3][i] = origin + (uint32_t)tip;
    }
    for (unsigned i = 0; i < 4; ++i) {
        out[i].vx = points[i][0];
        out[i].vy = points[i][1];
        out[i].vz = points[i][2];
    }
}
