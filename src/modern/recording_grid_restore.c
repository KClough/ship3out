/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "recording_restart.h"
#include <string.h>

void ship_recording_grid_restore(ShipRecordingRestart *state, Recording *recording)
{
    memcpy(state->classes, recording->classes, sizeof recording->classes);
    memcpy(state->entrants, recording->ships, sizeof recording->ships);
    ship_race_construct(state->grid);
    recording->previous_button_word = 0;
    recording->previous_pitch_axis = recording->previous_steer_axis = recording->previous_action_5_axis = 0;
}
