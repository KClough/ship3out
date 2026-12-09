/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_read_1a(Racer *racer, int32_t position, const uint16_t *bits)
{
    position = ship_recording_take_byte(bits, position, &racer->target_1a, &racer->recording.previous_steer_axis);
    racer->flags_0c |= 4;
    return position;
}
