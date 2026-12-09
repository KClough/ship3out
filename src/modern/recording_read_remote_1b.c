/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_read_remote_1b(Racer *source, Racer *target, int32_t position, const uint16_t *bits)
{
    position = ship_recording_take_byte(bits, position, &target->pitch_axis, &source->remote.previous_pitch_axis);
    target->flags_0c |= 0x100;
    return position;
}
