/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
#include "camera_chase_internal.h"
void ship_camera_attached(ViewCamera *camera, const Racer *racer, const Ship *ships)
{
    const Ship *ship = &ships[racer->ship_index];
    int32_t origin[3];
    camera->section = ship->section;
    ship_camera_attached_origin(origin, ship, false);
    ship_view_position(camera->object, origin[0], origin[1], origin[2]);
    camera->rot[1] = -ship->angle[1];
    camera->rot[0] = -ship->angle[0];
    camera->rot[2] = -ship->angle[2];
    ship_transform_rotation((TransformObject *)camera->object->rotation, -ship->angle[2],
                 -ship->angle[1], -ship->angle[0]);
}
