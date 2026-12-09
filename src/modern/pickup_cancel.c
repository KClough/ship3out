/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "pickup_install.h"
#include "racer_effects.h"
#include "sound_effects.h"
#include "sound_spatial.h"
#include "weapon_drain.h"

static void stop(const ShipWeapons *weapons, unsigned row, int32_t index)
{
    if (ship_racer_type_zero_mode_one(weapons->racers, index))
        ship_sound_spatial_update(weapons->sound, weapons->spatial, row, index != weapons->viewed, 256, 15, 15,
                                  -1, weapons->countdown, 0);
}

int32_t ship_pickup_cancel(int32_t index, const ShipWeapons *weapons)
{
    Ship *ships = weapons->ships;
    int32_t found = 0;
    for (int16_t i = 0; i < 30 && !found; i++) {
        CallbackRecord *record = &weapons->records[i];
        if (record->active <= 0 || record->ship_index != index)
            continue;
        const uint8_t kind = record->kind;
        if (kind != 2 && kind != 3 && kind != 5 && kind != 9 && kind != 11)
            continue;
        if (index > 14)
            abort();
        record->active = 0;
        found = 1;
        switch (kind) {
        case 2:
            ships[index].flags_ec &= ~0x10000u;
            stop(weapons, 8, index);
            break;
        case 3: {
            stop(weapons, 9, index);
            const uint8_t target = record->kind_data[0];
            if (target > 14)
                abort();
            weapons->drain->targeted[target] = 0;
            ships[target].flags_ec &= ~0x40000u;
            ships[index].flags_ec &= ~0x80000u;
            break;
        }
        case 5:
            ships[index].flags &= ~0x4000u;
            stop(weapons, 5, index);
            break;
        case 11:
            ships[index].flags_ec &= ~0x20000u;
            stop(weapons, 11, index);
            break;
        }
    }
    if (found && !(ships[index].flags_ec & 0x8000))
        ship_sound_effect_play(weapons->sound, weapons->spatial, 20, 128, 15, 15, 256, (ShipSoundPhase){0, 0});
    return found;
}
