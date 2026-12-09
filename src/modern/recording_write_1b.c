/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_write_1b(Racer *racer, int32_t position, uint16_t *bits)
{
    return ship_recording_put_byte(bits, position, racer->pitch_axis, &racer->recording.previous_pitch_axis);
}
