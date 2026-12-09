/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "heap.h"
#include "ship_abort.h"
void ship_bird_init(ShipBirds *birds, heap_blk *heap, TransformObject *root, Section *start, Section *viewed,
                     int32_t link_mode, uint8_t track)
{
    birds->bbird_count = 0;
    birds->gull_count = 0;
    birds->count = 0;
    if (link_mode)
        return;
    switch (track) {
    case 1:
        birds->gull_count = 16;
        break;
    case 4:
        birds->bbird_count = 16;
        break;
    case 18:
        birds->gull_count = 17;
        break;
    }
    const int32_t total = birds->bbird_count + birds->gull_count;
    if (total > 0) {
        birds->entries = ship_heap_alloc_rear(heap, (u32)total * sizeof *birds->entries);
        if (!birds->entries)
            abort();
        ship_bird_layout(birds, heap, root, start, viewed);
    }
    if (birds->gull_count > 0)
        ship_bird_place_gulls(birds, heap);
    if (birds->bbird_count > 0)
        ship_bird_place_bbirds(birds, heap, birds->bbird_count);
}
