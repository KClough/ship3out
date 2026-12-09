/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "pickup_install.h"
#include "racer_effects.h"
#include "ship_control.h"
#include "sound_effects.h"
#include "wipe/pad.h"

void ship_pickup_trigger(Ship *ship, int32_t index, const volatile ControlState *control,
                         const ShipPickupButtons *in)
{
    const ShipWeapons *weapons = in->install.weapons;
    uint32_t held = 0;
    bool armed = false;
    if (control->pressed_flags & 0x2000) {
        const uint8_t pickup = ship->pickup;
        held = control->flags;
        armed = pickup != 0;
    }
    if (!armed) {
        held = control->flags;
        if (!(held & 0x2000) || ship->pickup != 15) {
            return;
        }
    }
    ship->pickup_trigger_down_held = (held & PAD_DOWN) != 0;
    if (!(ship->flags & 0x4000) && !(ship->flags_ec & 0x30000)) {
        ship_pickup_fire(ship, index, ship->pickup, &in->install);
        if (in->redraw) {
            if ((uint32_t)index > 14)
                abort();
            const ShipPickupDraw draw = {in->random, in->four_reserved, *in->install.type8_taken, in->four_blocked};
            ship_pickup_draw(weapons->ships, index, &draw);
        }
    } else {
        if (ship->ship_index > 14)
            abort();
        const bool quiet = ship_racer_type_zero_mode_zero(weapons->racers, ship->ship_index);
        if (!quiet)
            ship_sound_effect_play(weapons->sound, weapons->spatial, 6, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
    }
}
