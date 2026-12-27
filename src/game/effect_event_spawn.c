/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_event_spawn(ShipEventStorage *storage, uint32_t id,
                             const VECTOR *position, const VECTOR *velocity,
                             const VECTOR *acceleration, uint32_t color,
                             uint32_t progress_rate, uint8_t size)
{
    storage->index = (storage->index + 1) & storage->mask;
    ++storage->lifetimes[storage->index];
    EventRec48 *record = &storage->records[storage->index];
    record->data[0] = position->vx;
    record->data[1] = position->vy;
    record->data[2] = position->vz;
    record->h_a[0] = (uint16_t)velocity->vx;
    record->h_a[1] = (uint16_t)velocity->vy;
    record->h_a[2] = (uint16_t)velocity->vz;
    record->h_b[0] = (uint16_t)acceleration->vx;
    record->h_b[1] = (uint16_t)acceleration->vy;
    record->h_b[2] = (uint16_t)acceleration->vz;
    record->src_word = color;
    record->word_24 = 0;
    record->stack_arg1 = progress_rate;
    record->pad_2c = 0;
    record->stack_arg2 = size;
    record->id = (uint8_t)id;
    record->active = 1;
    if (storage->index != storage->mask)
        storage->live[storage->index / 32] |= 1u << (storage->index % 32);
}
