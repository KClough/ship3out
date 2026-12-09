/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "route_markers.h"

void ship_route_marker_draw(ShipGameRenderer *game, ShipModelQueue *queue, int32_t mode,
                            const RouteMarker *marker, ObjectHeader *node,
                            const ShipRouteMarkerDraw *draw, unsigned slot_index)
{
    const uint32_t ignored = mode == 1 ? 2u : 1u, slot = mode == 1 ? 1u : 2u;
    const bool shown = (marker->section->visibility_stamp & ~ignored) == (game->frame | slot);
    if (!shown)
        return;
    node->transform->parent = draw->parent;
    ship_model_queue_push(game, queue, node, 0, 0, SCENE_OWNER_MARKER + slot_index);
    if (draw->disabled != 0)
        return;
    const bool lit = (marker->state & 1) != 0;
    const u16 width = lit ? 220 : 270, height = lit ? 512 : 622;
    const u8 rgb[3] = {lit ? 7 : 4, lit ? 21 : 12, lit ? 64 : 46};
    const int32_t phase = (draw->control << 5) & 4095;
    const int32_t edge[3] = {marker->edge_midpoint.vx, marker->edge_midpoint.vy,
                             marker->edge_midpoint.vz};
    const int32_t next[3] = {marker->next_midpoint.vx, marker->next_midpoint.vy,
                             marker->next_midpoint.vz};
    s32 first[3], second[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        const int32_t forward = (int32_t)((uint32_t)phase * ((uint32_t)next[axis] - (uint32_t)edge[axis]));
        first[axis] = edge[axis] + forward / 8000;
        /* Retail's backward product is the wrapped negation of forward, and
         * INT32_MIN negates to itself. Spelled out because gcc 16 folds
         * (-p) / 8000 into -(p / 8000) even under -fwrapv. */
        second[axis] = next[axis] + (forward == INT32_MIN ? forward : -forward) / 8000;
    }
    /* A sweep restarts when the phase wraps; its count ends the blend there. */
    const uint32_t key = SCENE_EFFECT_KEY_MARKER | (slot_index & 4095u) << 16 |
                         ((uint32_t)draw->control >> 7 & 32767u);
    ship_billboards_insert(draw->billboards, first, width, height, 1, 0, 1, rgb, key);
    ship_billboards_insert(draw->billboards, second, width, height, 1, 0, 1, rgb, key | 1u << 15);
}
