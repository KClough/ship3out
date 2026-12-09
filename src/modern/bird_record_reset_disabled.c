/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "random_records.h"
#include "effects.h"

void ship_bird_record_reset_disabled(ShipBirdRecord *record, ObjectHeader *model, uint32_t *state)
{
    record->model = model;
    record->mode = 1;
    record->seed = (int16_t)(ship_effect_random(state) & 0x1f);
    record->a = 31;
    record->b = 2;
    record->c = 1;
}
