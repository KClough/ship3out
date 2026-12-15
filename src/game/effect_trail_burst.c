/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "full_effects.h"
#include "ship_abort.h"

static void write_trail(DebrisTrailRing *ring, uint32_t *random_state, int32_t ship_index,
                        const int16_t selected[2], uint32_t wrap)
{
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
        ring->index = (int32_t)(((uint32_t)ring->index + 1u) & wrap);
    }
}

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
    write_trail(ring, random_state, ship_index, selected, (uint32_t)ring->mask * 2u - 1u);
}

void ship_full_trail_burst(const ShipWreckSmoke *in, int32_t index)
{
    const unsigned count = in->trail_choices->list.vertex_count;
    if (count < 2 || count > in->trail_count) return;
    ShipFullEffects *full = in->full;
    const unsigned start = (unsigned)ship_effect_random(&full->random) % count;
    const unsigned draw = (unsigned)ship_effect_random(&full->random);
    /* A repeated random trial can cycle forever. Walk the table from the
     * sampled entry, visiting every submask starting at the drawn one. */
    for (unsigned i = 0; i < count; ++i) {
        const unsigned first = (start + i) % count;
        const unsigned mask = in->trail_spans[first];
        const int16_t a = in->trail_order[first];
        if ((unsigned)a >= count) continue;
        unsigned bits = 0;
        do {
            const unsigned offset = bits ^ (draw & mask);
            const int16_t b = in->trail_order[(first + offset) % count];
            if ((unsigned)b < count && a != b) {
                /* The retail mask (31 * 2 - 1) wraps back to zero after
                 * two records. Keep one arc per distant wreck, not a pile
                 * of 60 overlapping arcs or a single slot shared by all. */
                full->debris.trails.index = 2 * index;
                write_trail(&full->debris.trails, &full->random, index, (int16_t[]){a, b},
                            2 * SCENE_DEBRIS_TRAILS - 1);
                return;
            }
            bits = (bits - mask) & mask;
        } while (bits);
    }
}
