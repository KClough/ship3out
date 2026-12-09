/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_read_remote_19(Racer *source, Racer *target, int32_t position, const uint16_t *bits)
{
    position = ship_recording_take_byte(bits, position, &target->target_19, &source->remote.previous_action_5_axis);
    target->flags_0c |= 2;
    return position;
}
