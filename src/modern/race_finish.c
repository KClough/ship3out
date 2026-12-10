/* Native 801274c4, recovered from ag3-decomp
 * 8cbb764f69a57a520f19d758fb93ccba88a0ca74; src/modern/UPSTREAM_NOTICE. */
#include "race_finish.h"
#include "pickup_install.h"
#include "racer_effects.h"
#include "resident_game.h"
#include "sound_effects.h"
#include "ship_abort.h"

void ship_race_finish(const ShipRaceFinish *state, Gte *gte)
{
    ShipRacerRuntime *runtime = state->runtime;
    Ship *ships = runtime->ships;
    Racer *racers = runtime->racers;
    CountdownState *countdown = state->countdown;
    if (runtime->count > 15) abort();
    int all_done = 0;
    if (runtime->race_mode == 7) {
        all_done = 1;
        for (unsigned i = 0; i < runtime->count; ++i)
            if (state->tallies[i] >= state->tallies[30]) all_done = 0;
    }
    for (unsigned i = 0; i < runtime->count; ++i) {
        if (state->wrecks[i] > 0 && countdown->halt != 1) {
            if (all_done) {
                ship_grid_restart(state->field, (int32_t)i);
                ship_racer_restart(runtime, (int32_t)i, &state->restart);
                if (state->playback_mode == 2) racers[i].f39c = state->camera;
                state->energy[i] = 0;
                state->energy_display[i] = 0;
                state->previous_energy[i] = 0;
                state->energy_fraction[i] = 0;
                state->wrecks[i] = -1;
                racers[i].f34c = 0;
                racers[i].lap_mark_flash_timer = 0;
                racers[i].final_lap_flash_timer = 0;
                ship_pickup_cancel((int32_t)i, state->weapons);
                if (ship_racer_type_zero(racers, (int32_t)i)) {
                    state->controls[i] = 255;
                    *state->shade = 0;
                }
                ship_sound_effect_play(state->weapons->sound, state->weapons->spatial,
                                       29, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
                ships[i].timer = 0;
            } else {
                if (!ship_racer_type_zero(racers, (int32_t)i)) ships[i].flags &= ~UINT32_C(0x40);
                if (state->wrecks[i] == 10)
                    ship_sound_effect_play(state->weapons->sound, state->weapons->spatial,
                                           29, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
            }
        }
        if (ship_racer_type_zero(racers, (int32_t)i)) {
            if ((ships[i].flags_ec & 0x8000) && (ships[i].flags & 0x40)) {
                ships[i].flags &= ~UINT32_C(0x10044);
                racers[i].destroyed = ships[i].flags_ec & 4 ? 3 : 4;
                racers[i].place = (uint8_t)(state->setup->entrant_count - 1);
                countdown->started = 2;
                racers[i].f39c = state->chase;
                if (ship_racers_all_inactive(racers, runtime->count) && runtime->race_mode == 6)
                    ship_race_points(state->points, gte);
            }
            if (runtime->race_mode != 7) {
                if (ships[i].lap_number > state->records->laps &&
                    (countdown->halt == 0 || countdown->run_on != 0) &&
                    (ships[i].flags & 0x40)) {
                    if (ship_racer_type_zero_mode_one(racers, (int32_t)i)) {
                        ship_sound_effect_play(state->weapons->sound, state->weapons->spatial,
                                               41, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
                        ship_sound_effect_play(state->weapons->sound, state->weapons->spatial,
                                               41, 255, 15, 15, 192, (ShipSoundPhase){0, 0});
                        ship_sound_effect_play(state->weapons->sound, state->weapons->spatial,
                                               41, 255, 15, 15, 128, (ShipSoundPhase){0, 0});
                    }
                    ships[i].timer = 0;
                    ships[i].flags = 0;
                    ships[i].autopilot_time_left = 0;
                    ship_boost_speed(ships, (int32_t)i);
                    ships[i].handler = state->autopilot;
                    racers[i].f39c = state->camera;
                    racers[i].destroyed = 1;
                    if (runtime->race_mode == 8 || state->setup->entrant_count >= 3 || runtime->race_mode == 1) {
                        if (runtime->participant_mode == 2) {
                            ship_race_records(state->records, (int32_t)i);
                            if (runtime->race_mode == 8 && state->challenge->result == 0)
                                state->challenge->result = (uint16_t)ships[*state->recording->selected].race_time;
                            ship_race_awards(state->awards, (int32_t)i);
                        }
                        if (runtime->race_mode == 1 && racers[i].place == 1) {
                            racers[i].destroyed = 5;
                            ship_recording_save(state->recording);
                        }
                    }
                    if (ship_racers_all_inactive(racers, runtime->count) && runtime->race_mode == 6)
                        ship_race_points(state->points, gte);
                    countdown->started = 2;
                }
            }
            if (runtime->race_mode == 7) {
                if ((ships[i].flags & 0x40) && state->tallies[i] >= state->tallies[30]) {
                    ship_boost_speed(ships, (int32_t)i);
                    for (unsigned j = 0; j < state->setup->entrant_count; ++j) {
                        int32_t index = state->field->order[j];
                        if (index < 0 || index >= 15) abort();
                        ships[index].flags &= ~UINT32_C(0x10040);
                        racers[index].place = (uint8_t)ship_race_place(ships, racers,
                            state->field->order, state->setup->entrant_count, index, gte);
                        if (ship_racer_type_zero(racers, index)) {
                            if (state->wrecks[index] < 0) ships[index].handler = state->autopilot;
                            ships[index].timer = 0;
                            ships[index].flags = 0;
                            ships[index].autopilot_time_left = 0;
                            racers[index].f39c = state->camera;
                            racers[index].destroyed = 2;
                        }
                    }
                    racers[i].f39c = state->replay;
                    countdown->started = 2;
                }
            }
        } else if (runtime->race_mode != 7) {
            if (ships[i].lap_number > state->records->laps && (ships[i].flags & 0x40)) {
                racers[i].place = (uint8_t)ship_race_place(ships, racers,
                    state->field->order, state->setup->entrant_count, (int32_t)i, gte);
                ships[i].flags &= ~UINT32_C(0x40);
                racers[i].destroyed = 1;
            }
        } else {
            if (*state->elimination_active == 0) *state->elimination_active = 1;
            if ((ships[i].flags & 0x40) && state->tallies[i] >= state->tallies[30]) {
                for (unsigned j = 0; j < state->setup->entrant_count; ++j) {
                    int32_t index = state->field->order[j];
                    if (index < 0 || index >= 15) abort();
                    if (ships[index].flags & 0x40) {
                        racers[index].place = (uint8_t)ship_race_place(ships, racers,
                            state->field->order, state->setup->entrant_count, index, gte);
                        if (ship_racer_type_zero(racers, index)) {
                            ships[index].handler = state->autopilot;
                            ships[index].timer = 0;
                            ships[index].flags = 0;
                            ships[index].autopilot_time_left = 0;
                            ship_boost_speed(ships, index);
                            racers[index].f39c = state->camera;
                            racers[index].destroyed = 2;
                            ships[index].flags &= ~UINT32_C(0x40);
                        } else {
                            ships[index].flags &= ~UINT32_C(0x40);
                        }
                    }
                }
                countdown->started = 2;
            }
        }
    }
}
