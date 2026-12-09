/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "ship_abort.h"
void ship_bird_restart(ShipBirds *birds, int32_t link_mode)
{
    if (link_mode)
        return;
    for (int32_t index = 0; index < birds->count; ++index) {
        const BirdSetup *setup = &birds->setups[index];
        BirdEntry *bird = &birds->entries[index];
        if (setup->disabled == 0) {
            if (index >= birds->bbird_count)
                abort();
            ship_bird_reset(birds, index);
            bird->species = 0;
            ship_bird_record_reset((ShipBirdRecord *)bird->state, birds->bbird_models[index], birds->random);
            ship_bird_place(birds, index, setup->selector, setup->count, setup->mode, setup->section,
                             &birds->bbird_frames);
        }
        if (setup->disabled == 1) {
            if (index >= birds->gull_count)
                abort();
            ship_bird_reset(birds, index);
            bird->species = 1;
            ship_bird_record_reset_disabled((ShipBirdRecord *)bird->state, birds->gull_models[index],
                                             birds->random);
            ship_bird_place(birds, index, setup->selector, setup->count, setup->mode, setup->section,
                             &birds->gull_frames);
        }
    }
}
