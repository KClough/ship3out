/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "full_effects.h"
#include "racer_effects.h"
#include "racer_state.h"
#include "effects.h"

void ship_effect_debris_burst(DebrisRing *ring, uint32_t *random_state,
                              const ShipDebrisBurst *context, int32_t index)
{
    const Ship *ship = &context->ships[index];
    const Racer *primary = context->primary_index == -1 ? NULL : &context->racers[context->primary_index];
    const bool visible = ship_racer_button_held(ship->view_mask, primary) ||
        (context->alternate_mode && ship_racer_effect_bit(context->racers, context->secondary_index, ship->view_mask));
    if (!visible && !context->full) return;
    if (!context->alternate_mode && context->mode == 2 && ship_racer_type_zero_mode_one(context->racers, index) &&
        (ship->flags & 0x10004)) return;
    ShipPitSpark *pit = context->pit;
    if (!visible) {
        if (!ship_full_effect_view(ship, context->racers, index, context->primary_index, context->visibility_mode) &&
            !(context->alternate_mode && ship_full_effect_view(ship, context->racers, index,
                                                              context->secondary_index, context->visibility_mode))) return;
        ring = &context->full->debris.debris;
        random_state = &context->full->random;
        pit = context->full->update.births.pit;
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
        if (pit)
            pit[ring->index] = (ShipPitSpark){x, z, (uint8_t)index, (uint8_t)step.phase, (uint8_t)step.count};
    }
}
