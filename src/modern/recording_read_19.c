/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_read_19(Racer *racer, int32_t position, const uint16_t *bits)
{
    position = ship_recording_take_byte(bits, position, &racer->target_19, &racer->recording.previous_action_5_axis);
    racer->flags_0c |= 2;
    return position;
}
