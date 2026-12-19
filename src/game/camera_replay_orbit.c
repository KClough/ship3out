/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
#include "scene_submit.h"
#include "gte_math.h"
#include <libgte.h>
#include "transform_ops.h"
void ship_camera_replay_orbit(ViewCamera *camera, Racer *racer, const Ship *ships,
                              uint8_t override, void (*reselect)(ViewCamera *, Racer *), Gte *gte, ShipMotionStep step)
{
    const Ship *ship = &ships[racer->ship_index];
    camera->section = ship->section;
    if (!step.phase) {
        if (racer->replay_camera_timer == 0) racer->replay_camera_timer = 150;
        racer->replay_camera_timer = (int16_t)(uint16_t)((uint16_t)racer->replay_camera_timer - 1u);
        if (override != 0) racer->replay_camera_timer = 0;
        if (racer->replay_camera_timer == 0) racer->f39c = reselect;
    }
    int32_t up[3];
    ship_camera_up(up, ship);
    int32_t phase = (int32_t)racer->replay_camera_timer * 8;
    if (step.phase && phase > 0) phase -= (int32_t)(8 * step.phase / step.count);
    int32_t position[3] = {
        (int32_t)((uint32_t)ship->pos.vx + (uint32_t)(rsin(ship->angle[0]) / 6)),
        (int32_t)((uint32_t)ship->pos.vy - 200u + (uint32_t)(ship->angle[1] >> 2)),
        (int32_t)((uint32_t)ship->pos.vz - (uint32_t)(rcos(ship->angle[0]) / 6))};
    position[0] = (int32_t)((uint32_t)position[0] + (uint32_t)(rsin(phase) >> 3));
    position[1] = (int32_t)((uint32_t)position[1] - 200u);
    position[2] = (int32_t)((uint32_t)position[2] + (uint32_t)(rcos(phase) >> 3));
    for (unsigned i = 0; i < 3; ++i)
        position[i] = (int32_t)((uint32_t)position[i] - (uint32_t)(up[i] >> 4));
    int32_t dx = (int32_t)((uint32_t)ship->pos.vx - (uint32_t)position[0]);
    int32_t dy = (int32_t)((uint32_t)ship->pos.vy - (uint32_t)position[1]);
    int32_t dz = (int32_t)((uint32_t)ship->pos.vz - (uint32_t)position[2]);
    int32_t distance = ship_square_root0(gte, (int32_t)((uint32_t)dx * (uint32_t)dx + (uint32_t)dz * (uint32_t)dz));
    ship_view_position(camera->object, (int32_t)(0u - (uint32_t)position[0]),
        (int32_t)(0u - (uint32_t)position[1]), (int32_t)(0u - (uint32_t)position[2]));
    camera->rot[0] = (int16_t)ratan2(dx, dz);
    camera->rot[1] = (int16_t)ratan2(dy, distance);
    ship_transform_camera_rotation((TransformObject *)camera->object->rotation, camera->rot[1], camera->rot[0], 0);
}
