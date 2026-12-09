/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "racer_damage.h"
#include "racer_effects.h"
#include "racer_feedback.h"
#include "sound_effects.h"

/* 80178368 / 801761f8: imported retail data tables. */
extern s32 weapon_damage_table[13];
extern const s32 class_effect_multipliers[8];

/* Retail multiplies, adds and shifts in 32-bit words. */
static int32_t wrap_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

void ship_damage(const ShipDamage *d, int32_t id, int32_t index, int32_t amount)
{
    if (index < 0 || index >= 15) abort();
    Racer *racer = &d->racers[index];
    Ship *ship = &d->ships[index];
    if (racer->destroyed) {
        return;
    }
    if (ship_racers_disabled(d->racers, d->wrecks, d->racer_count)) {
        return;
    }
    if (d->walk_mode == 1) {
        return;
    }

    int32_t amt = amount;
    if (amt == 0) {
        static const struct { int32_t id, entry, value, payload; } effects[] = {
            {1, 0, 0xb400, 0xee}, {12, 1, 0x12c00, 0xe6}, {13, 2, 0x15e00, 0xcc},
            {14, 3, 0x8000, 0xee}, {2, 4, 0xb400, 0xee}, {3, 5, 0xb400, 0xee},
            {15, 6, 0x8000, 0xee}, {5, 7, 0x8000, 0xee}, {0x80, 8, 0x4b00, 0xee},
            {0x82, 9, 0x8000, 0xe6}, {0x10, 10, 0, 0}, {0x81, 11, 0, 0},
            {0x83, 12, 0x8000, 0xcc},
        };
        for (unsigned i = 0; i < sizeof effects / sizeof *effects; ++i) {
            if (effects[i].id != id) continue;
            amt = weapon_damage_table[effects[i].entry];
            if (effects[i].value)
                ship_racer_feedback_effect(&racer->feedback, effects[i].value, 1, effects[i].payload);
            break;
        }
    }

    if (amt > 0) {
        if (ship->thrust_scalar > ship->base_max_thrust)
            ship->thrust_scalar = ship->base_max_thrust;
    }
    if (d->race_flags->zero_gate && id == 0x83) amt = 0;

    if (id != 0x80) {
        if (id != 0x83) {
            if (ship->cls >= 8) abort();
            amt = wrap_mul(amt, class_effect_multipliers[ship->cls]) >> 6;
        }
        if (ship_racer_type_zero(d->racers, index) && d->race_flags->shield_gate) {
            racer->f34c = 0;
            return;
        }
    }

    amt = wrap_mul(amt, 3) >> 1;
    if (d->challenge) {
        const int32_t mult = ship_racer_type_zero(d->racers, index) ? 2 : 3;
        switch (id) {
        case 0: case 1: case 2: case 3: case 5: case 13: case 14: case 15:
            amt = wrap_mul(amt, mult);
            break;
        case 12:
            amt = wrap_mul(amt, mult) >> 1;
            break;
        }
    }

    const bool targeted = d->phase == 1 && index == d->target;
    if (id == 0x80) {
        const int8_t pick = d->thrust_control;
        if (pick == 0) amt = -160;
        if (pick == 1) amt = -200;
        if (pick == 2) amt = -240;
        if (pick == 3) amt = -280;
        if (ship_racer_type_zero(d->racers, index) || targeted)
            amt = wrap_mul(amt, 3) >> 2;
    }

    if (ship_racer_type_zero(d->racers, index) && id != 0x80 && id != 0x83 && !targeted)
        racer->f34c = 0;
    if ((ship->flags & 0x4000) && amt > 0 && id != 0x83) amt = 0;

    int32_t fraction = (int32_t)((uint32_t)d->fractions[index] + (uint32_t)amt);
    if (fraction < 0) fraction = 0;
    d->fractions[index] = fraction;
    d->energies[index] = fraction >> 8;
    if (d->energy_cheat) {
        if (d->viewed_racer >= 15) abort();
        d->energies[d->viewed_racer] = 0;
    }

    if (d->energies[index] >= 100 && d->wrecks[index] == -1) {
        d->energies[index] = 100;
        if (ship_racer_type_zero(d->racers, index)) {
            d->wrecks[index] = 100;
            ship->flags &= ~(uint32_t)0x10004;
            racer->f39c = d->chase;
        } else {
            d->wrecks[index] = 15;
        }
    }

    if (ship->flags & 0x20000) {
        if (id == 0x82) d->timers5[index] = 120;
    } else if (id != 0x80 && id != 0x81 && id != 0x83 && id != 0x10) {
        d->timers11[index] = 120;
    }
    if (id == 0x81) d->timers5[index] = 120;

    if (d->previous[index] < 0x4c && d->energies[index] >= 0x4c && d->energies[index] < 100 &&
        ship_racer_type_zero_mode_one(d->racers, index)) {
        ship_sound_effect_play(d->sound, d->spatial, 0x25, 0xff, 0xf, 0xf, 0x100, (ShipSoundPhase){0, 0});
    }
    d->previous[index] = d->energies[index];
}
