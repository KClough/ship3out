/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_read_remote_1a(Racer *source, Racer *target, int32_t position, const uint16_t *bits)
{
    position = ship_recording_take_byte(bits, position, &target->target_1a, &source->remote.previous_steer_axis);
    target->flags_0c |= 4;
    return position;
}
