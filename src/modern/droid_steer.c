/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <libgte.h>
#include "rescue_droid.h"
#include "ship_geometry.h"
#include "collision_vectors.h"

void ship_droid_steer(ShipDroid *droid)
{
    const Section *s = droid->section, *n = s->next;
    const int32_t mx = (int32_t)((uint32_t)s->pos[0] + (uint32_t)n->pos[0]) >> 1;
    const int32_t mz = (int32_t)((uint32_t)s->pos[2] + (uint32_t)n->pos[2]) >> 1;
    const int32_t dx = (int32_t)((uint32_t)mx - (uint32_t)droid->pos.vx);
    const int32_t dy = (int32_t)((uint32_t)s->pos[1] - 3000u - (uint32_t)droid->pos.vy);
    const int32_t dz = (int32_t)((uint32_t)mz - (uint32_t)droid->pos.vz);
    const int16_t a = (int16_t)-ratan2(dx, dz);
    const int16_t near = (int16_t)(a - droid->yaw);
    const int16_t far = droid->yaw < 0 ? (int16_t)((int16_t)(a - 4096) - droid->yaw)
                                       : (int16_t)((int16_t)(a + 4096) - droid->yaw);
    droid->turn = (int16_t)(ship_abs(far) < ship_abs(near) ? far >> 6 : near >> 6);
    droid->push[0] = (-rsin(droid->yaw) * rcos(droid->pitch)) >> 15;
    droid->push[1] = dy >> 3;
    droid->push[2] = (rcos(droid->yaw) * rcos(droid->pitch)) >> 15;
    for (unsigned i = 0; i < 3; ++i) {
        droid->vel[i] = (int32_t)((uint32_t)droid->vel[i] + (uint32_t)droid->push[i]);
        droid->vel[i] -= droid->vel[i] >> 3;
    }
    droid->pos.vx = (int32_t)((uint32_t)droid->pos.vx + (uint32_t)(droid->vel[0] >> 6));
    droid->pos.vy = (int32_t)((uint32_t)droid->pos.vy + (uint32_t)(droid->vel[1] >> 6));
    droid->pos.vz = (int32_t)((uint32_t)droid->pos.vz + (uint32_t)(droid->vel[2] >> 6));
    droid->yaw = (int16_t)ship_angle_fold((int16_t)(droid->yaw + droid->turn));
}
