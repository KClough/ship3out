/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

static uint32_t scaled(int32_t value, int32_t scale) { return (uint32_t)((int32_t)((uint32_t)value * (uint32_t)scale) >> 12); }

void ship_effect_oriented_points(const ViewCamera *camera, const RacerResetEntry *record, const Ship *ship,
                                 int32_t width, int32_t length, SVECTOR *out0, SVECTOR *out1, SVECTOR *out2,
                                 SVECTOR *out3)
{
    const int32_t height = (int32_t)((uint32_t)width * 200u) >> 8;
    const int32_t base[3] = {camera->object->x, camera->object->y, camera->object->z};
    const int32_t center[3] = {record->center.vx, record->center.vy, record->center.vz};
    const int32_t up[3] = {ship->lateral_x, ship->lateral_y, ship->lateral_z};
    int16_t points[4][3];
    for (unsigned i = 0; i < 3; ++i) {
        const uint32_t back = (uint16_t)base[i] + (uint32_t)(uint16_t)center[i] - scaled(ship->dir[i], length);
        const uint32_t side = scaled(ship->up_axis[i], width), lift = scaled(up[i], height);
        points[0][i] = (int16_t)(back - side);
        points[1][i] = (int16_t)(back - lift);
        points[2][i] = (int16_t)(back + side);
        points[3][i] = (int16_t)(back + lift);
    }
    SVECTOR *const out[4] = {out0, out1, out2, out3};
    for (unsigned i = 0; i < 4; ++i) {
        out[i]->vx = points[i][0];
        out[i]->vy = points[i][1];
        out[i]->vz = points[i][2];
    }
}
