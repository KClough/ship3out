/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_lifecycle.h"
#include "event_core.h"
#include "event_data.h"

int32_t ship_event_sound_slot(const EventScript *script)
{
    for (unsigned channel = 0; channel < 6; ++channel) {
        int16_t position = 0;
        while (position < script->active[channel]) {
            uint32_t words[4];
            uint32_t opcode = ship_event_operation(script->stream[channel], position, words);
            position = (int16_t)(position + event_opcode_strides[opcode]);
            if (opcode >= 3 && opcode <= 6)
                position = script->active[channel];
            if (opcode == 12 && words[0] >= 21 && words[0] <= INT32_MAX)
                return (int32_t)(words[0] - 21);
        }
    }
    return -1;
}
