/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_lifecycle.h"
#include "event_data.h"

uint32_t ship_event_classify(const EventScript *script)
{
    uint32_t flags = 0;
    for (unsigned channel = 0; channel < 6; ++channel) {
        int16_t position = 0;
        while (position < script->active[channel]) {
            uint8_t opcode = script->stream[channel][position];
            if (opcode >= 3 && opcode <= 6)
                position = script->active[channel];
            else
                position = (int16_t)(position + event_opcode_strides[opcode]);
            if (opcode == 8) flags |= 2;
            else if (opcode == 12) flags |= 4;
            else if (opcode == 13) flags |= 8;
        }
    }
    return flags & 2 ? flags : flags | 1;
}
