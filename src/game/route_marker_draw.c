/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "route_markers.h"
#include "game_renderer_internal.h"

void ship_route_marker_draw(ShipGameRenderer *game, ShipModelQueue *queue, int32_t mode,
                            const RouteMarker *marker, ObjectHeader *node,
                            const ShipRouteMarkerDraw *draw, unsigned slot_index)
{
    const uint32_t ignored = mode == 1 ? 2u : 1u, slot = mode == 1 ? 1u : 2u;
    const uint32_t stamp = ship_game_watch_stamp(game->watch, marker->section);
    const bool shown = (stamp & ~ignored) == (game->frame | slot);
    const uint32_t owner = SCENE_OWNER_MARKER + slot_index;
    if (shown) {
        node->transform->parent = draw->parent;
        ship_model_queue_push(game, queue, node, 0, 0, owner);
    } else {
        if (!ship_scene_on || !(ship_scene_classic_full || ship_scene_full_world())) return;
        const MATRIX *pose = &marker->transform;
        SceneInstance instance = {.owner = owner, .mode = SCENE_MODEL_ORIENTED,
            .translation = {pose->t[0], pose->t[1], pose->t[2]}};
        for (unsigned k = 0; k < 9; ++k) instance.rotation[k] = pose->m[k / 3][k % 3];
        if (ship_scene_classic_full) ship_game_classic_detail(&node->list, &instance, NULL, 0);
        else ship_game_model_detail(&node->list, &instance, NULL, NULL);
    }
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
    ShipBillboards *boards = draw->billboards;
    for (unsigned side = 0; side < 2; ++side) {
        const s32 *pos = side ? second : first;
        const uint32_t id = key | side << 15;
        if (shown) {
            ship_billboards_insert(boards, pos, width, height, 1, 0, 1, rgb, id);
        } else if (!boards->block_insertion) {
            const unsigned i = boards->light_count++;
            boards->light_keys[i] = id;
            boards->extra_lights[i] = (QuadRecord){.pos = {pos[0], pos[1], pos[2]},
                .unk0c = width, .unk0e = height, .flags = 0x8001, .unk14 = 1,
                .unk15 = rgb[0], .unk16 = rgb[1], .unk17 = rgb[2]};
        }
    }
}
