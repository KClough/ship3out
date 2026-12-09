/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "camera_simulation.h"
#include "racer_effects.h"

void ship_view_toggle(int32_t index, const volatile ControlState *control, const ShipViewToggle *in)
{
    if ((uint32_t)index > 14)
        abort();
    Racer *racer = &in->racers[index];
    const uint8_t ship_index = racer->ship_index;
    const uint32_t pressed = control->pressed_flags;
    if (!(pressed & 0x1000))
        return;
    if (ship_index > 14)
        abort();
    Ship *ship = &in->ships[ship_index];
    if (ship->ship_index > 14)
        abort();
    if (ship_racer_type_zero_mode_zero(in->racers, ship->ship_index))
        return;
    if (in->blend_mode != 0)
        return;
    if (racer->f39c == in->reverse)
        return;
    const uint32_t state = ship->flags & 0x10004;
    if (state == 4 && in->alternate_blocked == 0) {
        racer->f39c = in->alternate;
        ship->flags |= 0x10004;
        return;
    }
    if (state == 4 || state == 0x10004) {
        racer->f39c = in->chase;
        ship->flags &= ~0x10004u;
        return;
    }
    racer->f39c = in->attached;
    ship->flags = (ship->flags | 4) & ~0x10000u;
}
