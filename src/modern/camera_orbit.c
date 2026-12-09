/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
#include "gte_math.h"
#include <libgte.h>
#include "transform_ops.h"
void ship_camera_orbit(ViewCamera *camera, const Racer *racer, const Ship *ships,
                       int32_t selected_index, Gte *gte)
{
    const Ship *ship = &ships[selected_index];
    camera->section = ship->section;
    /* The original discards a CPU-only up-vector calculation here. */
    int32_t x = (int32_t)((uint32_t)ship->pos.vx + (rsin(ship->angle[0]) >> 5));
    int32_t y = (int32_t)((uint32_t)ship->pos.vy - 1024u);
    int32_t z = (int32_t)((uint32_t)ship->pos.vz - (rcos(ship->angle[0]) >> 5));
    x = (int32_t)((uint32_t)x + (rsin(racer->replay_camera_timer * 8) >> 5));
    z = (int32_t)((uint32_t)z + (rcos(racer->replay_camera_timer * 8) >> 5));
    int32_t dx = (int32_t)((uint32_t)ship->pos.vx - (uint32_t)x);
    int32_t dy = (int32_t)((uint32_t)ship->pos.vy - (uint32_t)y);
    int32_t dz = (int32_t)((uint32_t)ship->pos.vz - (uint32_t)z);
    int32_t distance = ship_square_root0(gte, (uint32_t)dx * (uint32_t)dx + (uint32_t)dz * (uint32_t)dz);
    ship_view_position(camera->object, (int32_t)(0u - (uint32_t)x),
        (int32_t)(0u - (uint32_t)y), (int32_t)(0u - (uint32_t)z));
    camera->rot[0] = ratan2(dx, dz);
    int32_t pitch = ratan2(dy, distance);
    camera->rot[1] = pitch;
    ship_transform_camera_rotation((TransformObject *)camera->object->rotation, pitch, camera->rot[0], 0);
}
