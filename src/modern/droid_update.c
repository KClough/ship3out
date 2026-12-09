/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <libgte.h>
#include "rescue_droid.h"

void ship_droid_update(ShipDroid *droid, const Ship *ship, const ShipDroidFrame *frame)
{
    const unsigned other = ship->ship_index != frame->viewed;
    switch (droid->state) {
    case 2:
        if (droid->height > 0)
            droid->height = (int16_t)(droid->height - (int32_t)((uint32_t)frame->speed_scale << 5));
        else
            droid->height = 0;
        droid->pos.vx = ship->pos.vx;
        droid->pos.vy = (int32_t)((uint32_t)ship->pos.vy - (uint32_t)(droid->height + 500));
        droid->pos.vz = ship->pos.vz;
        droid->pos.vx = (int32_t)((uint32_t)droid->pos.vx + (uint32_t)((int32_t)((uint32_t)ship->dir[0] << 9) >> 12));
        droid->pos.vy = (int32_t)((uint32_t)droid->pos.vy + (uint32_t)((int32_t)((uint32_t)ship->dir[1] << 9) >> 12));
        droid->pos.vz = (int32_t)((uint32_t)droid->pos.vz + (uint32_t)((int32_t)((uint32_t)ship->dir[2] << 9) >> 12));
        for (unsigned i = 0; i < 3; ++i) droid->vel[i] = droid->push[i] = 0;
        droid->turn = 0;
        droid->yaw = (int16_t)(ship->angle[0] - droid->height);
        droid->timer = 512;
        droid->pos.vy = (int32_t)((uint32_t)droid->pos.vy - (uint32_t)(rsin(*frame->clock * 64) >> 5));
        (void)ship_sound_spatial_update(frame->sound, frame->spatial, 7, other, 256, 15, 15, 254,
                                        frame->countdown, 0);
        if (!(ship->flags & 1)) {
            droid->state = 3;
            droid->timer = 256;
            droid->section = ship->section;
        }
        break;
    case 3:
        ship_droid_steer(droid);
        droid->pos.vy = (int32_t)((uint32_t)droid->pos.vy - 16u);
        droid->timer = (int16_t)(droid->timer - frame->speed_scale);
        if (droid->timer <= 0) {
            droid->state = 0;
            droid->timer = 0;
        }
        (void)ship_sound_spatial_update(frame->sound, frame->spatial, 7, other, 256, 15, 15, -1,
                                        frame->countdown, 0);
        break;
    }
    *frame->clock = (int16_t)(*frame->clock + 1);
    droid->roll = (int16_t)(rsin(*frame->clock * 96) >> 7);
    droid->pitch = (int16_t)(rsin(*frame->clock * 80) >> 7);
}
