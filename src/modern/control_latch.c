/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "control_map.h"
void ship_control_latch(Racer *racers, uint16_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        Racer *racer = &racers[i];
        uint16_t previous = racer->held_pad_buttons;
        racer->previous_control_flags = racer->flags_0c;
        racer->flags_0c = 0;
        racer->held_pad_buttons = 0;
        racer->pressed_pad_buttons = 0;
        racer->previous_pad_buttons = previous;
    }
}
