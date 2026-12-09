/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_state.h"

void ship_racer_input_edges(Racer *racers, uint16_t count, uint8_t *pending, int8_t *latched)
{
    for (uint32_t i = 0; i < count; ++i) {
        Racer *racer = &racers[i];
        racer->pressed_control_flags = (racer->flags_0c ^ racer->previous_control_flags) & racer->flags_0c;
        racer->recording_suppressed_actions &= racer->flags_0c;
        racer->pressed_pad_buttons = racer->held_pad_buttons & (racer->held_pad_buttons ^ racer->previous_pad_buttons);
    }
    if (*pending) {
        *latched = 1;
        *pending = 0;
    } else {
        *latched = 0;
    }
}
