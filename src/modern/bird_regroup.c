/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "ship_abort.h"
void ship_bird_regroup(ShipBirds *birds, const BirdEntry *bird, Section *viewed)
{
    if (bird->placement_mode != 3)
        return;
    ShipBirdFrames *frames = bird->wing_frames;
    if (!frames)
        abort();
    Section *section = viewed;
    for (int i = 0; i < 10; ++i)
        section = section->prev;
    for (int32_t index = 0; index < birds->count; ++index) {
        const uint8_t id = bird->bird_id;
        if (birds->entries[index].group_id == id || index == id)
            ship_bird_place(birds, index, id, 3, 1, section, frames);
    }
}
