/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "heap.h"
#include "ship_abort.h"
/* One bird of a species: reset, flag byte 0, a fresh record holding the
 * species model, placement by its setup, then the colours. */
void ship_bird_place_species(ShipBirds *birds, heap_blk *heap, int32_t index, bool gull, const uint8_t color[3])
{
    const BirdSetup *setup = &birds->setups[index];
    if (index >= (gull ? birds->gull_count : birds->bbird_count))
        abort();
    ship_bird_reset(birds, index);
    BirdEntry *bird = &birds->entries[index];
    bird->species = gull;
    ShipBirdRecord *record = ship_heap_alloc_rear(heap, sizeof *record);
    if (!record)
        abort();
    bird->state = (u8 *)record;
    if (gull)
        ship_bird_record_reset_disabled(record, birds->gull_models[index], birds->random);
    else
        ship_bird_record_reset(record, birds->bbird_models[index], birds->random);
    ship_bird_place(birds, index, setup->selector, setup->count, setup->mode, setup->section,
                     gull ? &birds->gull_frames : &birds->bbird_frames);
    bird->point_red = color[0];
    bird->point_green = color[1];
    bird->point_blue = color[2];
}
void ship_bird_place_gulls(ShipBirds *birds, heap_blk *heap)
{
    static const uint8_t grey[3] = {0xc0, 0xc0, 0xc0};
    for (int32_t index = 0; index < birds->count; ++index)
        if (birds->setups[index].disabled == 1)
            ship_bird_place_species(birds, heap, index, true, grey);
}
