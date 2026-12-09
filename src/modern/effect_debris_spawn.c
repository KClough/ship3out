/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"
#include "effects.h"
void ship_effect_debris_spawn(DebrisRing *ring, uint32_t *random_state, int32_t count,
                              const VECTOR *position, const VECTOR *velocity, const ShipDebrisWall *wall)
{
    for (int32_t n = 0; n < count; ++n) {
        DebrisRecord *record = ship_debris_next(ring, wall);
        record->lifecycle[0] = 1; record->lifecycle[2] = 2; record->lifecycle[1] = 8;
        record->position[0] = position->vx;
        record->position[1] = position->vy;
        record->position[2] = position->vz;
        int32_t random = ship_effect_random(random_state);
        record->velocity[0] = (int32_t)((uint32_t)velocity->vx - 32u + (random & 63));
        random = ship_effect_random(random_state);
        record->velocity[1] = (int32_t)((uint32_t)velocity->vy - 32u + (random & 63));
        random = ship_effect_random(random_state);
        uint32_t z = (uint32_t)velocity->vz - 32u;
        record->head_rgb[0] = record->head_rgb[1] = record->head_rgb[2] = 0;
        record->tail_rgb[0] = record->tail_rgb[1] = record->tail_rgb[2] = 0;
        record->fade_span_or_direction = 8;
        record->velocity[2] = (int32_t)(z + (random & 63));
    }
}
