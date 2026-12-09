/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
static bool bird_outside(uint32_t camera_relative)
{
    return (uint32_t)(((int32_t)camera_relative >> 15) + 1) >= 2;
}
void ship_bird_proximity(ShipBirds *birds, const ViewObject *view)
{
    for (int32_t i = 0; i < birds->count; ++i) {
        const BirdEntry *bird = &birds->entries[i];
        if (bird->group_id != -1) {
            continue;
        }
        const bool outside_y = bird_outside((uint32_t)bird->y + (uint32_t)view->y);
        const bool outside_z = bird_outside((uint32_t)bird->z + (uint32_t)view->z);
        const bool outside = bird_outside((uint32_t)bird->x + (uint32_t)view->x) || outside_y || outside_z;
        /* Retail tests all three axes; bit 4 only matters outside. */
        if (!outside) {
            ship_bird_signal(birds, bird->bird_id, 3, 1);
        } else {
            ship_bird_signal(birds, bird->bird_id, 3, 0);
            if (bird->deactivate_out_of_range == 1)
                ship_bird_signal(birds, birds->entries[i].bird_id, 2, 0);
        }
    }
}
