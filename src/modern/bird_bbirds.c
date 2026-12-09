/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
void ship_bird_place_bbirds(ShipBirds *birds, heap_blk *heap, int32_t mode)
{
    const uint8_t color[3] = {0x40, 0x40, mode == 16 ? 0x80 : 0x40};
    for (int32_t index = 0; index < birds->count; ++index)
        if (birds->setups[index].disabled == 0)
            ship_bird_place_species(birds, heap, index, false, color);
}
