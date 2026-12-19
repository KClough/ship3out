/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
#include "gte_math.h"
#include <libgte.h>
#include "transform_ops.h"
void ship_camera_replay_fixed(ViewCamera *camera, Racer *racer, const Ship *ships,
                              VECTOR *position, uint8_t override,
                              void (*reselect)(ViewCamera *, Racer *), Gte *gte, ShipMotionStep step)
{
    const Ship *ship = &ships[racer->ship_index];
    if (!step.phase) {
        if (racer->replay_camera_timer == 0) {
            Section *section = ship->section->next;
            for (unsigned i = 0; i < 10; ++i) section = section->next;
            camera->section = section;
            position->vx = section->pos[0];
            position->vy = (int32_t)((uint32_t)section->pos[1] - 200u);
            position->vz = section->pos[2];
            racer->replay_camera_timer = 150;
        }
        racer->replay_camera_timer = (int16_t)(uint16_t)((uint16_t)racer->replay_camera_timer - 1u);
        if (override != 0) racer->replay_camera_timer = 0;
        if (racer->replay_camera_timer == 0) racer->f39c = reselect;
    }
    int32_t dx = (int32_t)((uint32_t)ship->pos.vx - (uint32_t)position->vx);
    int32_t dy = (int32_t)((uint32_t)ship->pos.vy - (uint32_t)position->vy);
    int32_t dz = (int32_t)((uint32_t)ship->pos.vz - (uint32_t)position->vz);
    int32_t distance = ship_square_root0(gte, (int32_t)((uint32_t)dx * (uint32_t)dx + (uint32_t)dz * (uint32_t)dz));
    ship_view_position(camera->object, (int32_t)(0u - (uint32_t)position->vx),
        (int32_t)(0u - (uint32_t)position->vy), (int32_t)(0u - (uint32_t)position->vz));
    camera->rot[0] = (int16_t)ratan2(dx, dz);
    camera->rot[1] = (int16_t)ratan2(dy, distance);
    ship_transform_camera_rotation((TransformObject *)camera->object->rotation, camera->rot[1], camera->rot[0], 0);
}
