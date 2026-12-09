/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_CAMERA_CHASE_INTERNAL_H
#define SHIP_MODERN_CAMERA_CHASE_INTERNAL_H
#include "racer.h"
#include "ship.h"
#include "view.h"
#include "effects.h"
#include "gte_math.h"
#include <libgte.h>
#include "transform_ops.h"
#include "motion_step.h"

enum { SHIP_REAR_CHASE_HEIGHT = 100 };

static inline void ship_camera_attached_origin(int32_t out[3], const Ship *ship, bool rear)
{
    int32_t up[3];
    ship_camera_up(up, ship);
    if (rear) {
        up[0] = -up[0];
        up[2] = -up[2];
    }
    up[1] += 2000;
    out[0] = (int32_t)((uint32_t)(up[0] >> 5) - (uint32_t)ship->pos.vx);
    out[1] = (int32_t)((uint32_t)(up[1] >> 5) - (uint32_t)ship->pos.vy);
    out[2] = (int32_t)((uint32_t)(up[2] >> 5) - (uint32_t)ship->pos.vz);
}

/* count > 1: a substep of a PAL update; the lag and height filters take the
 * step's share of PAL's relaxation (ship_motion_damping). */
static inline void ship_camera_chase_step(ViewCamera *camera, Racer *racer, const Ship *ships,
                        int32_t section_mode, int32_t height, Gte *gte, ShipMotionStep step)
{
    const Ship *ship = &ships[racer->ship_index];
    int32_t position[3] = {
        (int32_t)((uint32_t)ship->pos.vx + (uint32_t)(ship->dir[0] >> 3)),
        (int32_t)((uint32_t)ship->pos.vy + (uint32_t)(ship->dir[1] >> 3) - (uint32_t)height),
        (int32_t)((uint32_t)ship->pos.vz + (uint32_t)(ship->dir[2] >> 3))};
    camera->section = ship_effect_walk_section(camera->section,
        (VECTOR){position[0],position[1],position[2],0}, section_mode);
    int32_t delta[3] = {
        (int32_t)((uint32_t)ship->pos.vx - (uint32_t)position[0]),
        (int32_t)((uint32_t)ship->pos.vy - (uint32_t)position[1]),
        (int32_t)((uint32_t)ship->pos.vz - (uint32_t)position[2])};
    int32_t distance = ship_square_root0(gte, (int32_t)((uint32_t)delta[0] * (uint32_t)delta[0] + (uint32_t)delta[2] * (uint32_t)delta[2]));
    for (unsigned i = 0; i < 3; ++i) {
        int32_t scaled = (int32_t)((uint32_t)delta[i] * 77u);
        delta[i] = scaled >> 6;
        const int16_t before = camera->lag[i];
        int16_t lag = (int16_t)(uint16_t)((uint32_t)(int32_t)before - (uint32_t)(scaled >> 12));
        /* Original 8014b6a4(...,3) truncates toward zero. Its input is the
         * already narrowed signed halfword, not the pre-store difference. */
        lag = (int16_t)(lag - lag / 8);
        camera->lag[i] = (int16_t)(uint16_t)((uint32_t)(int32_t)before +
            (uint32_t)ship_motion_damping(step, (int32_t)lag - before, 1.0 / 8));
        position[i] = (int32_t)((uint32_t)position[i] + (uint32_t)(int32_t)camera->lag[i]);
    }
    int32_t length = ship_square_root0(gte, (int32_t)((uint32_t)delta[0] * (uint32_t)delta[0] +
        (uint32_t)delta[1] * (uint32_t)delta[1] + (uint32_t)delta[2] * (uint32_t)delta[2]));
    const int32_t offset = racer->camera_sink;
    const int32_t gained = (int32_t)((uint32_t)offset + (uint32_t)(length >> 7));
    const int32_t change = (int32_t)((uint32_t)gained - (uint32_t)(gained >> 4) - (uint32_t)offset);
    racer->camera_sink = (int32_t)((uint32_t)offset + (uint32_t)ship_motion_damping(step, change, 1.0 / 16));
    position[1] = (int32_t)((uint32_t)position[1] - (uint32_t)racer->camera_sink);
    ship_view_position(camera->object, (int32_t)(0u - (uint32_t)position[0]),
        (int32_t)(0u - (uint32_t)position[1]), (int32_t)(0u - (uint32_t)position[2]));
    camera->rot[2] = 0;
    camera->rot[0] = (int16_t)ratan2(delta[0], delta[2]);
    camera->rot[1] = (int16_t)ratan2(delta[1], distance);
    ship_transform_camera_rotation((TransformObject *)camera->object->rotation, camera->rot[1], camera->rot[0], 0);
}

#endif
