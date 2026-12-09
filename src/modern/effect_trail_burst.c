/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"
#include "ship_abort.h"

void ship_effect_trail_burst(DebrisTrailRing *ring, uint32_t *random_state,
                             const ObjectHeader *choices, const int16_t *order,
                             const uint8_t *spans, unsigned span_count, int32_t ship_index)
{
    const unsigned count = choices->list.vertex_count;
    if (!count || count > span_count) abort();
    int16_t selected[2];
    do {
        const unsigned first = (unsigned)ship_effect_random(random_state) % count;
        const unsigned offset = spans[first] & (unsigned)ship_effect_random(random_state);
        selected[0] = order[first];
        selected[1] = order[(first + offset) % count];
    } while (selected[0] == selected[1]);
    ++ring->lifetimes[ring->index / 2];
    for (unsigned i = 0; i < 2; ++i) {
        DebrisRecord *record = &ring->records[ring->index];
        record->lifecycle[0] = 1;
        record->lifecycle[2] = 3;
        record->lifecycle[1] = 60;
        record->head_rgb[0] = (uint8_t)ship_index;
        record->head_rgb[1] = (uint8_t)(ship_effect_random(random_state) & 127);
        record->head_rgb[2] = (uint8_t)(ship_effect_random(random_state) | 192);
        record->tail_rgb[0] = (uint8_t)(ship_effect_random(random_state) & 127);
        record->tail_rgb[1] = (uint8_t)(ship_effect_random(random_state) & 127);
        record->tail_rgb[2] = (uint8_t)(ship_effect_random(random_state) | 192);
        record->fade_span_or_direction = selected[i];
        ring->index = (int32_t)(((uint32_t)ring->index + 1u) & ((uint32_t)ring->mask * 2u - 1u));
    }
}
