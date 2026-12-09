/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "gte_native.h"
#include "scene_record.h"
#include "ship_abort.h"
void ship_bird_project(ShipBirds *birds, int32_t link_mode, const ViewObject *view, ShipHudPackets *hud,
                        ShipGameRenderer *game, ShipModelQueue *queue)
{
    if (link_mode != 0 || birds->count <= 0)
        return;
    Gte *gte = birds->gte;
    for (int32_t i = 0; i < birds->count; ++i) {
        BirdEntry *bird = &birds->entries[i];
        if (bird->active == 0 || bird->shown == 0)
            continue;
        ship_gte_vector(gte, 0, (int32_t)((uint32_t)bird->x + (uint32_t)view->x),
                        (int32_t)((uint32_t)bird->y + (uint32_t)view->y),
                        (int32_t)((uint32_t)bird->z + (uint32_t)view->z));
        gte_execute(gte, SHIP_GTE_RTPS);
        const uint32_t sxy = gte_read_data(gte, 14);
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
        if (bird->depth_class != 2 && bird->wing_frames && ship_scene_on &&
            ship_scene_in_range(bird->x, bird->y, bird->z))
            ship_bird_draw(game, NULL, bird, bird->wing_frames, (unsigned)i, true);
        if (bird->depth_class == 1)
            ship_hud_point(hud, (int16_t)sxy, (int16_t)(sxy >> 16), bird->point_red, bird->point_green,
                           bird->point_blue, depth, 0);
    }
    for (int32_t i = 0; i < birds->count; ++i) {
        BirdEntry *bird = &birds->entries[i];
        if (bird->active == 0 || bird->shown == 0 || bird->depth_class != 2)
            continue;
        if (!bird->wing_frames)
            abort();
        ship_bird_turn(birds, bird);
        const bool record = ship_scene_on && ship_scene_in_range(bird->x, bird->y, bird->z);
        ship_bird_draw(game, queue, bird, bird->wing_frames, (unsigned)i, record);
    }
}
