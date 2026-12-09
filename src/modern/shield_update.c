/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "sound_game.h"
#include "racer_effects.h"
#include "weapon_dispatch.h"

static unsigned owner_index(const CallbackRecord *record)
{
    if (record->ship_index >= 15) abort();
    return record->ship_index;
}

int ship_status_countdown(CallbackRecord *record, const Racer *racers, int32_t speed_scale,
                          int32_t viewed, ShipSoundState *sound, ShipSoundSpatial *spatial,
                          unsigned row)
{
    record->active = (int16_t)((uint32_t)record->active - (uint16_t)speed_scale);
    if (record->active < 0x33 && (int32_t)((uint32_t)record->active + (uint32_t)speed_scale) >= 0x33 &&
        ship_racer_type_zero_mode_one(racers, (int32_t)owner_index(record)))
        ship_sound_effect_play(sound, spatial, 0x1e, 0xff, 0xf, 0xf, 0x100, (ShipSoundPhase){0, 0});
    if (record->active > 0) return 0;
    record->active = 0;
    if (ship_racer_type_zero_mode_one(racers, (int32_t)owner_index(record)))
        ship_sound_spatial_update(sound, spatial, row, record->ship_index != viewed, 0x100, 0xf, 0xf, -1, 0, 0);
    return 1;
}

void ship_shield_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    if (ship_status_countdown(record, weapons->racers, weapons->speed_scale, weapons->viewed,
                              weapons->sound, weapons->spatial, 8))
        weapons->ships[owner_index(record)].flags_ec &= ~0x10000u;
}
