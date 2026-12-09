/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_read_1b(Racer *racer, int32_t position, const uint16_t *bits)
{
    position = ship_recording_take_byte(bits, position, &racer->pitch_axis, &racer->recording.previous_pitch_axis);
    racer->flags_0c |= 0x100;
    return position;
}
