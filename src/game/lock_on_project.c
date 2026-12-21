/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
#include "scene_overlay.h"
#include <libgte.h>
#ifdef SHIP_PSX
#include "psx.h"
#include "game_state.h"
#endif

void ship_lock_on_project(ShipLockOn *lock, int32_t slot, const Ship *target, const ViewCamera *camera,
                          int32_t aspect, Gte *gte, ShipLockOnOverlay *overlay)
{
    const ViewObject *view = camera->object;
    int16_t x = (int16_t)(uint32_t)((uint32_t)target->pos.vx + (uint32_t)view->x);
    int16_t y = (int16_t)(uint32_t)((uint32_t)target->pos.vy + (uint32_t)view->y);
    int16_t z = (int16_t)(uint32_t)((uint32_t)target->pos.vz + (uint32_t)view->z);
#ifdef SHIP_PSX
    if (psx_interpolate && psx_drawing_motion) {
        const unsigned ship = target - race_ships;
        x += psx_ship_offset(ship, 0);
        y += psx_ship_offset(ship, 1);
        z += psx_ship_offset(ship, 2);
    }
#endif
    gte_write_data(gte, 0, (uint16_t)x | (uint32_t)(uint16_t)y << 16);
    gte_write_data(gte, 1, (uint32_t)(int32_t)z);
    gte_execute(gte, 0x4a180001);
    if (gte_read_ctrl(gte, 31) & 0x80460000u) {
        lock->blocked[slot] = 1;
        if (overlay) overlay->view.screen = 0;
        return;
    }
    const uint32_t sxy = gte_read_data(gte, 14);
    const int32_t sx = (int16_t)sxy, sy = (int16_t)(sxy >> 16);
    int32_t depth = (int32_t)gte_read_data(gte, 19);
    if (!depth)
        depth = 1;
    lock->blocked[slot] = 0;
    int32_t scale = 0xbb80 / depth;
    if (scale > 80)
        scale = 80;
    const int32_t widen = (int32_t)((uint32_t)lock->weight[slot] * 4u);
    int32_t ry = scale >> 1;
    int32_t rx = (int32_t)((uint32_t)ry * (uint32_t)aspect) / 160;
    rx = (int32_t)((uint32_t)rx + (uint32_t)widen);
    ry = (int32_t)((uint32_t)ry + (uint32_t)widen);
    if (ry < 8)
        ry = 8;
    if (rx < 8)
        rx = 8;
    lock->visible[slot] = 1;
    const int32_t phase = (int16_t)lock->phase[slot];
    if (ship_scene_on && overlay) {
        overlay->view = ship_scene_effect_camera(gte);
        overlay->anchor[0] = x;
        overlay->anchor[1] = y;
        overlay->anchor[2] = z;
        ship_scene_overlay_check(&overlay->view, overlay->anchor, sxy, "lock-on");
    }
    for (int32_t k = 0; k < 4; ++k) {
        VECTOR *corner = &lock->vertices[slot][k];
        const int32_t dx = (int32_t)((uint32_t)rx * (uint32_t)rsin(phase + k * 0x400)) >> 12;
        const int32_t dy = (int32_t)((uint32_t)ry * (uint32_t)rcos(phase + k * 0x400)) >> 12;
        corner->vx = sx + dx;
        corner->vy = sy + dy;
        if (overlay) {
            overlay->xy[k][0] = dx;
            overlay->xy[k][1] = dy;
        }
    }
}
