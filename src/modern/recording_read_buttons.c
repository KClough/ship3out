/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_read_buttons(Racer *racer, int32_t position, const uint16_t *bits, int32_t *speed_scale)
{
    if (!ship_recording_bit(bits, position)) {
        *speed_scale = (int32_t)ship_recording_buttons_apply(racer, racer->recording.previous_button_word);
        return position + 1;
    }
    uint16_t buttons = (uint16_t)ship_recording_value(bits, position + 1, 16);
    *speed_scale = (int32_t)ship_recording_buttons_apply(racer, buttons);
    racer->recording.previous_button_word = buttons;
    return position + 17;
}
