/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
ObjectHeader *ship_bird_bbird_model(ShipBirds *birds, heap_blk *heap, TransformObject *root, ShipBirdFrames *frames)
{
    uint8_t colors[2][3];
    for (unsigned c = 0; c < 3; ++c)
        colors[0][c] = (uint8_t)(ship_effect_random(birds->random) & 0x3f);
    for (unsigned c = 0; c < 2; ++c)
        colors[1][c] = (uint8_t)((ship_effect_random(birds->random) & 0x1f) + 8);
    colors[1][2] = 0x80;
    return ship_bird_model_build(birds->gte, heap, root, "BBird", colors, 0xf, 0x50, frames);
}
