/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }

void ship_effect_spawn_step(SpawnRecord *record, uint32_t *random_state)
{
    record->x = add(record->x, record->a.vx);
    record->y = add(record->y, record->a.vy);
    record->z = add(record->z, record->a.vz);
    record->a.vx = add(record->a.vx, record->b.vx);
    record->a.vy = add(record->a.vy, record->b.vy);
    record->a.vz = add(record->a.vz, record->b.vz);
    if (record->enabled == 1) {
        record->scale = add(record->scale, record->decay);
        record->size = add(record->size, record->random);
        record->angle = add(record->angle, record->drift);
        record->drift = add(record->drift, record->zero);
        if (record->scale < 0)
            record->scale = 0;
        if (record->size < 0)
            record->size = 0;
        if (record->size > 4096)
            record->size = 4096;
    }
    if (record->enabled == 2) {
        if (record->state <= 0 && record->kind == 0) {
            record->scale = add(record->scale, record->decay);
            if (record->scale < 0)
                record->scale = 0;
        }
        /* Retail builds a grey particle from four more draws, then never
         * emits it; only the draws survive. */
        const bool extra_draws = ship_effect_random(random_state) % 5 == 1;
        if (extra_draws)
            for (unsigned draw = 0; draw < 4; ++draw)
                ship_effect_random(random_state);
    }
    if (record->enabled == 0) {
        record->size = add(record->size, record->random);
        if (record->size < 0)
            record->size = 0;
    }
}
