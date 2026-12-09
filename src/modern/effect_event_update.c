/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_event_update(ShipEventStorage *storage, uint32_t *random_state)
{
    for (unsigned i = 0; i < storage->mask; ++i) {
        EventRec48 *record = &storage->records[i];
        if (record->active == 0)
            continue;
        record->word_24 += record->stack_arg1;
        if (record->word_24 >= 4096 && record->word_24 <= INT32_MAX) {
            record->active = 0;
        } else if (record->id != 0) {
            uint16_t bx = record->h_b[0], by = record->h_b[1], bz = record->h_b[2];
            int32_t ax = record->h_a[0] + ((int16_t)bx >> 2);
            int32_t ay = record->h_a[1] + ((int16_t)by >> 2);
            int32_t az = record->h_a[2] + ((int16_t)bz >> 2);
            record->h_a[0] = (uint16_t)ax;
            record->h_a[1] = (uint16_t)ay;
            record->h_a[2] = (uint16_t)az;
            record->data[0] += (int16_t)ax;
            record->data[1] += (int16_t)ay;
            record->data[2] += (int16_t)az;
            if ((uint8_t)(record->id - 4) < 2) {
                record->h_b[0] = (uint16_t)(bx - ((int16_t)bx >> 5));
                record->h_b[1] = (uint16_t)(by - ((int16_t)by >> 5));
                record->h_b[2] = (uint16_t)(bz - ((int16_t)bz >> 5));
            }
        } else {
            for (unsigned axis = 0; axis < 3; ++axis) {
                record->h_a[axis] += record->h_b[axis];
                record->data[axis] += (int16_t)record->h_a[axis];
            }
        }
        /* Retail draws even when this update just expired an id-3 record. */
        if (record->id == 3 && !(ship_effect_random(random_state) & 7))
            record->pad_2c = 1;
    }
}
