/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "birds.h"
#include "gte_native.h"
#include "scene_record.h"
#include "ship_abort.h"

static bool bird_detail(ShipGameRenderer *game, const BirdEntry *bird, unsigned slot)
{
    if (!ship_scene_on || (ship_scene_classic && !ship_scene_classic_full) || !bird->wing_frames ||
        !ship_scene_in_range(bird->x, bird->y, bird->z))
        return false;
    ship_bird_draw(game, NULL, bird, bird->wing_frames, slot, true);
    return true;
}

void ship_bird_observe(ShipBirds *birds, int32_t link_mode, const ViewObject *view, Gte *gte,
                       ShipBirdSamples *samples)
{
    unsigned projected = 0;
    if (samples) samples->projected = 0;
    if (link_mode != 0 || birds->count <= 0)
        return;
    if (birds->count > SHIP_BIRD_SLOTS) abort();
    for (int32_t i = 0; i < birds->count; ++i) {
        BirdEntry *bird = &birds->entries[i];
        if (!bird->active || !bird->shown) continue;
        projected |= 1u << i;
        ship_gte_vector(gte, 0, (int32_t)((uint32_t)bird->x + (uint32_t)view->x),
                        (int32_t)((uint32_t)bird->y + (uint32_t)view->y),
                        (int32_t)((uint32_t)bird->z + (uint32_t)view->z));
        gte_execute(gte, SHIP_GTE_RTPS);
        const int32_t depth = (int32_t)gte_read_data(gte, 19);
        bird->depth_class = 0;
        if (depth > 0) {
            if ((uint32_t)depth < (uint32_t)bird->near_depth)
                bird->depth_class = 2;
            else if ((uint32_t)depth < (uint32_t)bird->far_depth)
                bird->depth_class = 1;
            else
                bird->shown = 0;
        }
        if (samples && bird->depth_class == 1) {
            samples->point[i].xy = gte_read_data(gte, 14);
            samples->point[i].depth = depth;
        }
    }
    if (samples) samples->projected = projected;
    for (int32_t i = 0; i < birds->count; ++i) {
        BirdEntry *bird = &birds->entries[i];
        if ((projected & (1u << i)) && bird->depth_class == 2)
            ship_bird_turn(birds, bird);
    }
}

void ship_bird_emit(const ShipBirds *birds, const ShipBirdSamples *samples, ShipHudPackets *hud,
                    ShipGameRenderer *game, ShipModelQueue *queue)
{
    for (int32_t i = 0; i < birds->count; ++i) {
        const BirdEntry *bird = &birds->entries[i];
        if (!(samples->projected & (1u << i))) {
            if (bird->active && !bird->shown && bird->update_offscreen && ship_scene_on &&
                (ship_scene_classic_full || ship_scene_full_world()))
                bird_detail(game, bird, (unsigned)i);
            continue;
        }
        const bool detailed = bird->depth_class != 2 && bird_detail(game, bird, (unsigned)i);
        if (bird->depth_class == 1) {
            const uint32_t sxy = samples->point[i].xy;
            const int32_t depth = samples->point[i].depth;
            const int32_t point = hud->point_count;
            ship_hud_point(hud, (int16_t)sxy, (int16_t)(sxy >> 16), bird->point_red, bird->point_green,
                           bird->point_blue, depth, 0);
            /* Keep the native packet and its place in the 32-point budget. */
            if (ship_scene_classic_full && detailed && hud->point_count != point) {
                const TILE_1 *tile = &hud->points[point][hud->buffer];
                ship_scene_classic_replace(tile, tile + 1);
            }
        }
    }
    for (int32_t i = 0; i < birds->count; ++i) {
        const BirdEntry *bird = &birds->entries[i];
        if (!(samples->projected & (1u << i)) || bird->depth_class != 2)
            continue;
        if (!bird->wing_frames)
            abort();
        const bool record = ship_scene_on && ship_scene_in_range(bird->x, bird->y, bird->z);
        ship_bird_draw(game, queue, bird, bird->wing_frames, (unsigned)i, record);
    }
}
