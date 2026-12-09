/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"
#include "racer_effects.h"
#include "racer_state.h"
#include "effects.h"

void ship_effect_debris_burst(DebrisRing *ring, uint32_t *random_state,
                              const ShipDebrisBurst *context, int32_t index)
{
    const Ship *ship = &context->ships[index];
    uint32_t word = ship->view_mask;
    /* Retail's path: 1 alternate, 2 held, 4 mode 2, 8 type zero mode one,
     * 16 flagged, 32 effect bit. */
    uint32_t path = context->alternate_mode ? 1u : 0;
    if (ship_racer_button_held((int32_t)word, context->primary_index == -1 ? NULL : &context->racers[context->primary_index]))
        path |= 2;
    if (!context->alternate_mode) {
        if (path & 2 && context->mode == 2) {
            path |= 4;
            if (ship_racer_type_zero_mode_one(context->racers, index)) {
                path |= 8;
                if (ship->flags & 0x10004) path |= 16;
            }
        }
        if (!(path & 2) || path & 16) {
            return;
        }
    } else if (!(path & 2)) {
        if (ship_racer_effect_bit(context->racers, context->secondary_index, word)) path |= 32;
        else {
            return;
        }
    }
    const int32_t count = ship_racer_type_zero(context->racers, index) && !context->alternate_mode ? 32 : 8;
    const ShipMotionStep step = context->step;
    const int32_t inner = ship_motion_delta(step, count), total = inner + ship_motion_delta(step, count * 2);
    for (int32_t i = 0; i < total; ++i) {
        const bool wide = i >= inner;
        const int32_t mask = wide ? 511 : 255, bias = wide ? 255 : 128;
        DebrisRecord *record = ship_debris_next(ring, NULL);
        record->lifecycle[0] = 1; record->lifecycle[2] = 0; record->lifecycle[1] = 1;
        const int16_t x = (ship_effect_random(random_state) & mask) - bias;
        const int16_t z = (ship_effect_random(random_state) & mask) - bias;
        record->position[0] = (uint32_t)ship->pos.vx + (uint32_t)x;
        record->position[1] = (uint32_t)ship->pos.vy + 200u;
        record->position[2] = (uint32_t)ship->pos.vz + (uint32_t)z;
        record->velocity[0] = record->velocity[2] = 0;
        record->velocity[1] = wide ? -((ship_effect_random(random_state) & 63) + 32) : -100;
        record->head_rgb[0] = (ship_effect_random(random_state) & 63) + 16;
        record->head_rgb[1] = (ship_effect_random(random_state) & 63) + 96;
        record->head_rgb[2] = ship_effect_random(random_state) | 192;
        record->tail_rgb[0] = record->tail_rgb[1] = record->tail_rgb[2] = 0;
        record->fade_span_or_direction = 0;
        if (context->pit)
            context->pit[ring->index] = (ShipPitSpark){x, z, (uint8_t)index, (uint8_t)step.phase, (uint8_t)step.count};
    }
}
