/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_spawn(ShipSpawnEffects *state, uint32_t *random_state, int32_t x, int32_t y, int32_t z,
                       int32_t owner, const VECTOR *a, const VECTOR *b, int32_t kind, int32_t size,
                       int32_t count)
{
    for (unsigned slot = 0; slot < 4; ++slot) {
        SpawnRecord *record = &state->records[slot];
        if (record->life > 0)
            continue;
        record->life = 1;
        record->x = x;
        record->y = y;
        record->z = z;
        record->count = (int16_t)count;
        record->enabled = 1;
        record->owner = (int16_t)owner;
        record->active = 1;
        record->duration = (int16_t)(ship_effect_random(random_state) % 10 + 20);
        record->initial_duration = record->duration;
        record->size = size;
        record->kind = kind;
        record->a.vx = a->vx;
        record->a.vy = a->vy;
        record->a.vz = a->vz;
        record->b.vx = b->vx;
        record->b.vy = b->vy;
        record->b.vz = b->vz;
        ship_effect_random(random_state);
        /* Count 1: retail shifts 128 by ((r % 64 - 32) << 12) + 12, which the
         * MIPS shifter masks to 12. */
        record->scale = count == 1 ? 128 << 12 : 0x30000;
        record->decay = -(record->scale / record->duration);
        record->random = ship_effect_random(random_state) % 31;
        record->angle = ship_effect_random(random_state) % 4095;
        record->drift = ship_effect_random(random_state) % 48 - 24;
        record->zero = 0;
        record->state = 0;
        return;
    }
}
