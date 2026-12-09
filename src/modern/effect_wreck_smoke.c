/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"
#include "camera_simulation.h"
#include "racer_effects.h"

/* Approved M-only correction: retail's colour code bytes are unwritten stack. */
#define WRECK_SMOKE 0x404040u

static void wreck_particle(const ShipWreckSmoke *in, uint8_t id, int32_t spin_mask, int32_t spin_bias,
                           const VECTOR *position, const VECTOR *velocity, Section *section)
{
    static const VECTOR zero;
    const uint32_t rate = (uint32_t)(ship_effect_random(in->random_state) & 0x3f) + 0x80;
    const uint32_t delta = (uint32_t)(ship_effect_random(in->random_state) & 1) + 3;
    const uint32_t spin = (uint32_t)((ship_effect_random(in->random_state) & spin_mask) - spin_bias);
    ship_effect_particle_spawn(in->particles, in->random_state, id, position, velocity, &zero,
                               WRECK_SMOKE, rate, 8, delta, spin, section);
}

void ship_effect_wreck_smoke(const ShipWreckSmoke *in, int32_t index)
{
    const Ship *ship = &in->ships[index];
    const int32_t peek = ship_random_peek(in->random_a, in->random_b);
    const int32_t offset_peek = ship_random_offset_peek(in->random_a, in->random_b);
    const int32_t wide_peek = ship_random_wide_peek(in->random_a, in->random_b);
    if (ship->flags_ec & 0x8000) {
        if (peek & 3) return;
    } else if (!ship_racer_type_zero(in->racers, index) && offset_peek & 7) {
        return;
    }
    /* Retail builds the point in an SVECTOR: each axis keeps its low 16 bits. */
    const uint32_t scale = (uint32_t)((wide_peek & 0x1ff) - 200);
    const VECTOR position = {
        (int16_t)((uint32_t)ship->pos.vx + (uint32_t)((peek & 0x7f) - 63) +
                  (uint32_t)((int32_t)((uint32_t)ship->dir[0] * scale) >> 11)),
        (int16_t)((uint32_t)ship->pos.vy + (uint32_t)((int32_t)((uint32_t)ship->dir[1] * scale) >> 11)),
        (int16_t)((uint32_t)ship->pos.vz + (uint32_t)((offset_peek & 0x7f) - 63) +
                  (uint32_t)((int32_t)((uint32_t)ship->dir[2] * scale) >> 11)),
        0};
    const VECTOR velocity = {0, -(wide_peek & 3), 0, 0};
    if (!ship_racer_effect_bit(in->racers, in->viewed->ship_index, ship->view_mask)) return;

    if (ship->flags_ec & 0x8000) {
        if ((ship_effect_random(in->random_state) & 7) != 1)
            wreck_particle(in, 0, 0x1f, 16, &position, &velocity, ship->section);
        else if (!(in->ships[in->racers[index].ship_index].flags_ec & 4))
            wreck_particle(in, 1, 0xf, 7, &position, &velocity, ship->section);
        return;
    }
    const bool hidden = in->ships[in->racers[index].ship_index].flags_ec & 4;
    if (in->trails_enabled)
        ship_effect_trail_burst(in->trails, in->random_state, in->trail_choices, in->trail_order,
                                in->trail_spans, in->trail_count, index);
    if (hidden) return;
    uint32_t glow = 0;
    for (unsigned shift = 0; shift < 24; shift += 8)
        glow |= (uint32_t)((ship_effect_random(in->random_state) & 0x1f) + 0x40) << shift;
    static const VECTOR zero;
    ship_effect_event_spawn(in->events, 3, &position, &velocity, &zero, glow, 0xff, 4);
    if ((ship_effect_random(in->random_state) & 7) == 1) {
        ship_effect_particle_sequence(in->particles, 4, &position, glow, 0x40, 0, ship->section, false);
        wreck_particle(in, 1, 0xf, 7, &position, &velocity, ship->section);
    } else {
        wreck_particle(in, 0, 0x1f, 16, &position, &velocity, ship->section);
    }
    ship_effect_particle_sequence(in->particles, 3, &position, WRECK_SMOKE, 0x40, 0, ship->section, true);
}
