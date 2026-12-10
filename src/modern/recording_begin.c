/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"
#include <stddef.h>
#include <string.h>
_Static_assert(offsetof(Racer, remote) == offsetof(Racer, recording) + sizeof(Recording) &&
               offsetof(Racer, droid) == offsetof(Racer, remote) + sizeof(Recording),
               "the two recording owners are adjacent to each other and the droid");

void ship_recording_begin(Recording *recording, const Racer *racer, int32_t index, const ShipRecordingSetup *setup)
{
    const int32_t player = index != setup->viewed;
    recording->rng_seed = setup->seed;
    recording->pickup_rng_state = setup->random;
    recording->extra = setup->map->action[5][player][1] > 0x8fef;
    recording->cursor = 0;
    recording->last_cursor = 0;
    recording->mode = racer->control_kind;
    recording->stopped = 0;
    recording->modes[0] = racer->control_kind;
    recording->mode_slot = 0;
    recording->previous_pitch_axis = 0;
    recording->previous_steer_axis = 0;
    recording->previous_action_5_axis = 0;
    recording->offsets[0] = 0;
    recording->previous_button_word = 0;
    recording->track_id = setup->setup->track_id;
    recording->speed_class = setup->setup->speed_class;
    recording->clock = 999999;
    recording->race_phase = (uint8_t)setup->phase;
    recording->racer_count = setup->setup->entrant_count;
    memcpy(recording->classes, setup->classes, sizeof recording->classes);
    memcpy(recording->ships, setup->ships, sizeof recording->ships);
    memset(recording->bits, 0, 0x3000);
}
