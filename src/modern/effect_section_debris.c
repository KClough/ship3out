/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"
#include "effects.h"
void ship_effect_section_debris(DebrisRing *ring, uint32_t *random_state,
                                Section *section, uint32_t ship_flags, int32_t height, int32_t *progress)
{
    int32_t count = *progress >> 5;
    for (int32_t i = 0; i < count; ++i) {
        if (!(section->flags & 1)) {
            DebrisRecord *record = ship_debris_next(ring, NULL);
            record->lifecycle[0] = 1; record->lifecycle[2] = 1; record->lifecycle[1] = 20;
            int32_t random = ship_effect_random(random_state);
            record->position[0] = (int32_t)((uint32_t)section->pos[0] + (random & 8191) - 4096u);
            random = ship_effect_random(random_state);
            record->position[1] = (int32_t)(0u - (uint32_t)height - (random & 4095));
            random = ship_effect_random(random_state);
            record->velocity[0] = 0; record->velocity[1] = 360; record->velocity[2] = 0;
            record->head_rgb[0] = record->head_rgb[1] = record->head_rgb[2] = 0;
            record->tail_rgb[0] = record->tail_rgb[1] = record->tail_rgb[2] = 0;
            record->fade_span_or_direction = 0;
            record->position[2] = (int32_t)((uint32_t)section->pos[2] + (random & 8191) - 4096u);
        }
        if (i & 1) section = (ship_flags & 8) ? section->next : section->prev;
    }
    if (count < 16) ++*progress;
}
