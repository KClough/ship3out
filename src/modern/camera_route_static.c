/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_route_internal.h"
void ship_camera_route_static(ShipCameraRoute *context, int32_t pos[3], int32_t *blend,
                              int32_t *pull, int32_t *distance, int32_t range, const Ship *ship)
{
    context->trace.range = range;
    const CircuitEntry *entry = context->entry;
    if (entry->position_mode == -1 || entry->position_mode == 1) {
        pos[0] = entry->position_x; pos[1] = entry->position_y; pos[2] = entry->position_z;
    } else {
        pos[0] = ship->pos.vx; pos[1] = ship->pos.vy; pos[2] = ship->pos.vz;
    }
    *blend = entry->blend; *pull = entry->pull; *distance = entry->distance;
    ship_camera_route_viewport(context, ship, entry);
    ship_camera_route_offsets(pos, ship, entry->forward_offset, entry->lateral_offset, entry->vertical_offset);
}
