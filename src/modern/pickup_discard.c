/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "pickup_install.h"
#include "racer_effects.h"
#include "ship_control.h"
#include "sound_effects.h"

void ship_pickup_discard(Ship *ship, int32_t index, const volatile ControlState *control,
                         const ShipPickupButtons *in)
{
    const ShipWeapons *weapons = in->install.weapons;
    if (!(control->pressed_flags & 0x8000)) {
        return;
    }
    if (!ship_pickup_cancel(index, weapons) && ship->pickup != 0) {
        if (ship->pickup == 4)
            *in->four_reserved = 0;
        if (ship->ship_index > 14)
            abort();
        if (!ship_racer_type_zero_mode_zero(weapons->racers, ship->ship_index))
            ship_sound_effect_play(weapons->sound, weapons->spatial, 20, 128, 15, 15, 256, (ShipSoundPhase){0, 0});
        ship->pickup = 0;
    }
    if (in->redraw) {
        if ((uint32_t)index > 14)
            abort();
        const ShipPickupDraw draw = {in->random, in->four_reserved, *in->install.type8_taken, in->four_blocked};
        ship_pickup_draw(weapons->ships, index, &draw);
    }
}
