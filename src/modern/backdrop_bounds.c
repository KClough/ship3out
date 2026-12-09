/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "backdrop_storage.h"
#include "event_scene.h"
#include "model_geometry.h"
void ship_backdrop_bounds(ShipBackdropBounds *bounds, ObjectHeader *head, Gte *gte)
{
    bounds->kind = SHIP_BACKDROP_BOUND_OWNER;
    bounds->result.owner = bounds;
    ObjectHeader *model = ship_object_prefix_find(head, "TANK2");
    if (model) {
        bounds->result.radius = ship_model_bounds(model, 2, &bounds->position[0], 3, gte);
        bounds->kind = SHIP_BACKDROP_BOUND_RADIUS;
    }
    model = ship_object_prefix_find(head, "TANK6");
    if (model) {
        bounds->result.radius = ship_model_bounds(model, 2, &bounds->position[1], 1, gte);
        bounds->kind = SHIP_BACKDROP_BOUND_RADIUS;
    }
}
