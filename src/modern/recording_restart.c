/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "recording_restart.h"
#include "racer_effects.h"
#include "ship_abort.h"

void ship_recording_restart(ShipRecordingRestart *state)
{
    if (state->racer_count > 15) abort();
    for (int32_t i = 0; i < state->racer_count; ++i) {
        if (!ship_racer_type_zero_mode_one(state->racers, i)) continue;
        Racer *source = &state->racers[i];
        bool remote = state->grid->race_mode == 1;
        Recording *recording = remote ? &source->remote : &source->recording;
        state->seed = recording->rng_seed;
        state->random = recording->pickup_rng_state;
        state->query_seed = state->seed;
        recording->mode = recording->modes[0];
        recording->cursor = 0;
        int32_t target = remote ? state->selected : i;
        if ((uint32_t)target >= 15 || !state->start_handler ||
            (!remote && !state->camera_handler)) abort();
        Racer *racer = &state->racers[target];
        racer->pressed_control_flags = 0;
        if (remote) racer->flags_0c = racer->previous_control_flags = 0;
        racer->recording_suppressed_actions = 0;
        ship_recording_grid_restore(state, recording);
        Ship *ship = &state->grid->ships[target];
        ship->handler = state->start_handler;
        if (remote) ship->flags_ec |= 1;
        recording->mode_slot = 1;
        if (!remote) racer->f39c = state->camera_handler;
    }
    state->reset = 0;
}
