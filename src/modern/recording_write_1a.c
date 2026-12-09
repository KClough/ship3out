/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_write_1a(Racer *racer, int32_t position, uint16_t *bits)
{
    return ship_recording_put_byte(bits, position, racer->target_1a, &racer->recording.previous_steer_axis);
}
