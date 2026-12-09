/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_lifecycle.h"
#include "event_core.h"
#include "event_data.h"
#include "bios_libc.h"

void ship_event_emitters_register(ShipEventEmitters *emitters, EventScript *script)
{
    for (unsigned channel = 0; channel < 6; ++channel) {
        int16_t position = 0;
        while (position < script->active[channel]) {
            uint32_t words[4];
            uint32_t opcode = ship_event_operation(script->stream[channel], position, words);
            if (opcode >= 3 && opcode <= 6)
                position = script->active[channel];
            if (opcode == 13) {
                if (emitters->count < 16) {
                    ShipEventEmitter *entry = &emitters->entries[emitters->count];
                    entry->script = script;
                    ++emitters->count;
                    entry->kind = words[0];
                    entry->offset[0] = words[1];
                    entry->offset[1] = words[2];
                    entry->offset[2] = words[3];
                } else {
                    ship_bios_printf(stdout, "AnimObject FATAL ERROR : Particle fx Points limit exceeded\n");
                }
            }
            position = (int16_t)(position + event_opcode_strides[opcode]);
        }
    }
}
