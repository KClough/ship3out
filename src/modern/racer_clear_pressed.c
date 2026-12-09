/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_state.h"

void ship_racer_clear_pressed(Racer *racers, uint16_t count)
{
    for (uint32_t i = 0; i < count; ++i)
        racers[i].pressed_pad_buttons = 0;
}
