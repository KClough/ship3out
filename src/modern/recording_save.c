/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "recording_save.h"
#include <string.h>

void ship_recording_save(const ShipRecordingSave *state)
{
    int32_t index = *state->selected;
    *state->result_pending = 1;
    Racer *racer = &state->racers[index];
    racer->recording.clock = state->ships[index].race_time;
    uint16_t *saved = racer->remote.bits;
    racer->remote = racer->recording;
    racer = &state->racers[*state->selected];
    racer->remote.bits = saved;
    memcpy(saved, racer->recording.bits, 0x3000);
    state->racers[*state->selected].remote.stopped = 0;
}
