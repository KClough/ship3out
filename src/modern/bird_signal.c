/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
#include "random_records.h"
void ship_bird_signal(ShipBirds *birds, int32_t id, int32_t selector, int32_t value)
{
    selector &= 0xff;
    for (int32_t i = 0; i < birds->count; ++i) {
        BirdEntry *bird = &birds->entries[i];
        if (bird->group_id != id && bird->bird_id != id) continue;
        switch (selector) {
        case 0:
            ((ShipBirdRecord *)bird->state)->mode = (u8)value;
            break;
        case 1:
            bird->orbit_phase_or_timer = (s16)((ship_effect_random(birds->random) & value) + (value >> 1));
            break;
        case 2:
            bird->active = (u8)value;
            break;
        case 3:
            bird->shown = (u8)value;
            break;
        }
    }
}
