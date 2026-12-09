/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "racer_recording.h"

void ship_recording_write(Racer *racer, const Ship *ship, uint8_t gate_limit, uint16_t speed_scale, int32_t clock)
{
    Recording *recording = &racer->recording;
    int32_t position = recording->cursor;
    uint8_t mode = racer->control_kind;
    /* Slot 31 is reserved for the terminator. Once full, don't advance into
     * unwritten mode slots or read past the table on later race frames. */
    if (recording->mode_slot >= 31) {
        recording->stopped = 1;
    } else if (recording->modes[recording->mode_slot] != mode) {
        uint8_t slot = ++recording->mode_slot;
        if (slot >= 31) {
            recording->stopped = 1;
        } else {
            recording->modes[slot] = mode;
            recording->offsets[slot] = position;
            recording->offsets[slot + 1] = 0;
        }
    }
    if (recording->stopped == 0 && position <= 0x17fff && ship->lap_number <= gate_limit) {
        int32_t buttons = ship_recording_buttons(racer, speed_scale);
        position = buttons != recording->previous_button_word
            ? ship_recording_put(recording->bits, position, (uint32_t)buttons, 16) : position + 1;
        recording->previous_button_word = (uint16_t)buttons;
        if (mode == 2 || mode == 3) {
            position = ship_recording_write_1a(racer, position, recording->bits);
            if (mode == 3)
                position = ship_recording_write_1b(racer, position, recording->bits);
            else if (recording->extra == 1)
                position = ship_recording_write_19(racer, position, recording->bits);
        }
        recording->cursor = position;
    }
    const bool over = recording->cursor + 12 > 0x18000;
    if (over) recording->stopped = 1;
    recording->last_cursor = recording->cursor;
    recording->clock = clock;
}
