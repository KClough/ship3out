/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
#include "camera_chase_internal.h"

void ship_camera_reverse(ViewCamera *camera, Racer *racer, const Ship *ships,
                          int32_t section_mode, Gte *gte)
{
    ship_camera_reverse_step(camera, racer, ships, section_mode, gte, (ShipMotionStep){0});
}

void ship_camera_reverse_step(ViewCamera *camera, Racer *racer, const Ship *ships,
                               int32_t section_mode, Gte *gte, ShipMotionStep step)
{
    /* Retail discards the pure neighbor query's result. It neither mutates
     * state nor touches GTE, so no unused scan or artificial time is added. */
    const Ship *ship = &ships[racer->ship_index];
    if (ship->flags & 4) {
        int32_t origin[3];
        camera->section = ship->section;
        ship_camera_attached_origin(origin, ship, true);
        ship_view_position(camera->object, origin[0], origin[1], origin[2]);
        camera->rot[1] = ship->angle[1];
        camera->rot[0] = (int16_t)(uint16_t)(2048u - (uint16_t)ship->angle[0]);
        camera->rot[2] = ship->angle[2];
        ship_transform_rotation((TransformObject *)camera->object->rotation, camera->rot[2], camera->rot[1], camera->rot[0]);
        return;
    }
    ship_camera_chase_step(camera, racer, ships, section_mode, SHIP_REAR_CHASE_HEIGHT, gte, step);
}
