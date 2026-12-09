/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_particle_burst(ShipParticleStorage *storage, uint32_t *random_state,
                                const VECTOR *position, Section *section)
{
    static const VECTOR velocity = {0, -4, 0, 0}, acceleration = {0, 0, 0, 0};
    uint32_t color = 0;
    for (unsigned shift = 0; shift < 24; shift += 8)
        color |= (uint32_t)((ship_effect_random(random_state) & 0x1f) + 0x40) << shift;
    /* Retail leaves this stack byte unwritten; the call site holds 0x80. */
    color |= 0x80000000u;
    const uint32_t rate = (uint32_t)(ship_effect_random(random_state) & 0x7f) + 0x80;
    const uint32_t spin = (uint32_t)(ship_effect_random(random_state) & 0x1f) - 0x10u;
    ship_effect_particle_spawn(storage, random_state, 1, position, &velocity, &acceleration,
                               color, rate, 0x10, 4, spin, section);
    ship_effect_particle_sequence(storage, 3, position, color, 0x40, 0, section, true);
    const uint32_t size = (uint32_t)(ship_effect_random(random_state) & 0x1f) + 0x20;
    ship_effect_particle_sequence(storage, 4, position, color, size, 0, section, false);
}
