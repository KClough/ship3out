/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "racer_effects.h"
#include "ship_neighbor.h"
#include "sound_effects.h"
#include "weapon_dispatch.h"
#include "weapon_drain.h"

void ship_drain_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipDrain *in = weapons->drain;
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* retail reads past the 15 ships */
    Ship *ships = weapons->ships;
    const int32_t own = in->lap_slots[ships[owner].lap_slot].pos;
    const int32_t other = ship_neighbor_active(ships, in->order, in->count, (int32_t)owner);
    bool follows = false;
    if (other != -1) {
        if (other < 0 || other >= 15) abort(); /* retail reads past the 15 ships */
        if ((ships[owner].section->flags & 0x10) == (ships[other].section->flags & 0x10)) {
            int32_t gap = in->lap_slots[ships[other].lap_slot].pos - own;
            if (gap < 0)
                gap += in->lap_length;
            follows = (uint32_t)(gap + 3) < 0x33;
        }
    }
    if (!follows) {
        record->active = 0;
        if (ship_racer_type_zero(weapons->racers, (int32_t)owner))
            ship_sound_effect_play(weapons->sound, weapons->spatial, 20, 128, 15, 15, 256, (ShipSoundPhase){0, 0});
        return;
    }
    record->kind_data[0] = (uint8_t)other;
    if (ship_racer_type_zero_mode_one(weapons->racers, (int32_t)owner))
        ship_sound_effect_play(weapons->sound, weapons->spatial, 16, 100, 15, 15, 256, (ShipSoundPhase){0, 0});
    record->callback = ship_drain_update;
    record->notify = ship_drain_draw;
    const int32_t pitch = ships[other].flags_ec & 0x20000 ? 0x80 : 0x100;
    if (ship_racer_type_zero_mode_one(weapons->racers, (int32_t)owner))
        ship_sound_spatial_update(weapons->sound, weapons->spatial, 9, owner != (uint32_t)weapons->viewed, pitch,
                                  15, 15, 255, weapons->countdown, 0);
    ships[other].flags_ec |= 0x40000;
    ships[owner].flags_ec |= 0x80000;
}
