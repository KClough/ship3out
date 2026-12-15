/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "full_effects.h"
#include "camera_simulation.h"
#include "racer_effects.h"

/* Approved G-only correction: retail's colour code bytes are unwritten stack. */
#define WRECK_SMOKE 0x404040u

static void wreck_particle(ShipParticleStorage *particles, uint32_t *random, uint8_t id, int32_t spin_mask, int32_t spin_bias,
                           const VECTOR *position, const VECTOR *velocity, Section *section)
{
    static const VECTOR zero;
    const uint32_t rate = (uint32_t)(ship_effect_random(random) & 0x3f) + 0x80;
    const uint32_t delta = (uint32_t)(ship_effect_random(random) & 1) + 3;
    const uint32_t spin = (uint32_t)((ship_effect_random(random) & spin_mask) - spin_bias);
    ship_effect_particle_spawn(particles, random, id, position, velocity, &zero,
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
    const int32_t viewer = in->viewed->ship_index;
    const bool visible = ship_racer_effect_bit(in->racers, viewer, ship->view_mask);
    if (!visible && (!in->full || !ship_full_effect_view(ship, in->racers, index, viewer, in->visibility_mode)))
        return;
    ShipParticleStorage *particles = visible ? in->particles : &in->full->particles;
    uint32_t *random = visible ? in->random_state : &in->full->random;
    const uint32_t scale = (uint32_t)((wide_peek & 0x1ff) - 200);
    VECTOR position = {
        (int32_t)((uint32_t)ship->pos.vx + (uint32_t)((peek & 0x7f) - 63) +
                  (uint32_t)((int32_t)((uint32_t)ship->dir[0] * scale) >> 11)),
        (int32_t)((uint32_t)ship->pos.vy + (uint32_t)((int32_t)((uint32_t)ship->dir[1] * scale) >> 11)),
        (int32_t)((uint32_t)ship->pos.vz + (uint32_t)((offset_peek & 0x7f) - 63) +
                  (uint32_t)((int32_t)((uint32_t)ship->dir[2] * scale) >> 11)),
        0};
    const VECTOR velocity = {0, -(wide_peek & 3), 0, 0};
    if (visible) {
        /* Only retail builds this point in an SVECTOR. */
        position.vx = (int16_t)position.vx;
        position.vy = (int16_t)position.vy;
        position.vz = (int16_t)position.vz;
    }

    if (ship->flags_ec & 0x8000) {
        if ((ship_effect_random(random) & 7) != 1)
            wreck_particle(particles, random, 0, 0x1f, 16, &position, &velocity, ship->section);
        else if (!(in->ships[in->racers[index].ship_index].flags_ec & 4))
            wreck_particle(particles, random, 1, 0xf, 7, &position, &velocity, ship->section);
        return;
    }
    const bool hidden = in->ships[in->racers[index].ship_index].flags_ec & 4;
    if (in->trails_enabled) {
        if (visible) {
            if (in->full) {
                in->full->trails[2 * index].lifecycle[0] = 0;
                in->full->trails[2 * index + 1].lifecycle[0] = 0;
            }
            ship_effect_trail_burst(in->trails, random, in->trail_choices, in->trail_order,
                                    in->trail_spans, in->trail_count, index);
        } else if (!in->trails->records[0].lifecycle[0] || in->trails->records[0].head_rgb[0] != index) {
            /* Do not draw a second attached arc while retail owns this one. */
            ship_full_trail_burst(in, index);
        }
    }
    if (hidden) return;
    uint32_t glow = 0;
    for (unsigned shift = 0; shift < 24; shift += 8)
        glow |= (uint32_t)((ship_effect_random(random) & 0x1f) + 0x40) << shift;
    static const VECTOR zero;
    ship_effect_event_spawn(visible ? in->events : &in->full->events, 3, &position, &velocity, &zero, glow, 0xff, 4);
    if ((ship_effect_random(random) & 7) == 1) {
        ship_effect_particle_sequence(particles, 4, &position, glow, 0x40, 0, ship->section, false);
        wreck_particle(particles, random, 1, 0xf, 7, &position, &velocity, ship->section);
    } else {
        wreck_particle(particles, random, 0, 0x1f, 16, &position, &velocity, ship->section);
    }
    ship_effect_particle_sequence(particles, 3, &position, WRECK_SMOKE, 0x40, 0, ship->section, true);
}
