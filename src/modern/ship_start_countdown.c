/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"
#include "racer_effects.h"

void ship_start_countdown(Ship *ship, const Racer *racers, int32_t speed_scale, int32_t *countdown)
{
    if (ship->timer == 0x14c && !ship_racer_type_zero_mode_zero(racers, ship->ship_index))
        *countdown = 0x14c;
    ship->timer = ship->timer > 0 ? (int32_t)((uint32_t)ship->timer - (uint32_t)speed_scale) : 0;
    if (!ship_racer_type_zero_mode_zero(racers, ship->ship_index))
        *countdown = (int32_t)((uint32_t)*countdown - 1u);
}
