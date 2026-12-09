/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "racer_effects.h"
#include "racer_feedback.h"
#include "weapon_dispatch.h"
#include "weapon_drain.h"

static void drain_stop(CallbackRecord *record, const ShipWeapons *weapons, unsigned target, unsigned source)
{
    const unsigned owner = record->ship_index;
    if (ship_racer_type_zero_mode_one(weapons->racers, (int32_t)owner))
        ship_sound_spatial_update(weapons->sound, weapons->spatial, 9, owner != (uint32_t)weapons->viewed, 0x100,
                                  15, 15, -1, weapons->countdown, 0);
    record->active = 0;
    Ship *ships = weapons->ships;
    uint8_t *targeted = weapons->drain->targeted;
    if (target == record->kind_data[0]) {
        ships[target].flags_ec &= ~0x40000u;
        ships[source].flags_ec &= ~0x80000u;
        targeted[target] = 0;
    } else {
        ships[source].flags_ec &= ~0x40000u;
        ships[target].flags_ec &= ~0x80000u;
        targeted[source] = 0;
    }
}

void ship_drain_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipDrain *in = weapons->drain;
    const ShipDamage *damage = in->damage;
    unsigned source = record->ship_index, target = record->kind_data[0];
    if (source > 14 || target > 14) abort(); /* retail reads past the 15 ships */
    Ship *ships = weapons->ships;
    bool close = false;
    if (source != target && !(ships[target].flags_ec & 0x10000) &&
        (ships[source].section->flags & 0x10) == (ships[target].section->flags & 0x10)) {
        int32_t gap = in->lap_slots[ships[target].lap_slot].pos - in->lap_slots[ships[source].lap_slot].pos;
        if (gap < 0)
            gap += in->lap_length;
        close = (uint32_t)(gap + 3) < 0x33;
    }
    in->targeted[target] = 1;
    in->targeted[source] = 0;
    if (ships[target].flags_ec & 0x20000) {
        const unsigned swapped = target;
        target = source;
        source = swapped;
        in->targeted[target] = 1;
        in->targeted[source] = 0;
    }
    record->active = (int16_t)((uint32_t)(uint16_t)record->active - (uint16_t)weapons->speed_scale);
    if (record->active <= 0 || !(ships[target].flags_ec & 0x40000) || !(ships[source].flags_ec & 0x80000) ||
        (ships[target].flags_ec & 0x10000))
        drain_stop(record, weapons, target, source);
    if (!close || damage->fractions[source] <= 0 || damage->energies[target] > 100 || (ships[target].flags & 0x4000)) {
        drain_stop(record, weapons, target, source);
        return;
    }
    ship_racer_feedback_effect(&damage->racers[target].feedback, 0x8000, 1, 0xcc);
    damage->fractions[source] -= 64;
    if (damage->fractions[source] < 0)
        damage->fractions[source] = 0;
    damage->energies[source] = damage->fractions[source] >> 8;
    damage->fractions[target] = (int32_t)((uint32_t)damage->fractions[target] + 64u);
    damage->energies[target] = damage->fractions[target] >> 8;
    ship_damage(damage, 0, (int32_t)target, 0);
    if (damage->energies[target] == 100)
        ship_kill_credit(damage->racers, damage->wrecks, damage->racer_count, (int32_t)target, (int32_t)source,
                         damage->phase, in->scores, in->tallies, in->league);
}
