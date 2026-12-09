/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"

void ship_bird_frame(ShipBirds *birds, BirdEntry *bird)
{
    ShipBirdRecord *record = (ShipBirdRecord *)bird->state;
    if (bird->movement_kind == 0) {
        ship_bird_mode_step(birds, bird, record);
        ship_bird_steer(birds, bird, record);
    } else if (record->b == 0) {
        record->a = 31;
        record->b = 4;
        record->c = 1;
    }
    uint16_t step = (uint16_t)record->c;
    record->seed = (int16_t)((uint32_t)(uint16_t)record->seed + (uint32_t)(uint16_t)record->b * step);
    if (record->seed >= record->a) {
        record->seed = record->a;
        record->c = (int16_t)-(int32_t)step;
    }
    if (record->seed <= 0) {
        record->seed = 0;
        record->b = 0;
    }
}
