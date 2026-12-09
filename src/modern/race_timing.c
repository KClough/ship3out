/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_timing.h"
#include "racer_effects.h"
#include "ship_geometry.h"
#include "ship_abort.h"
#include <math.h>

/* Retail indexes Ship+0xf8 by lap; later laps continue through the following
 * contiguous words. Native layouts differ before 0xf8, so name the aliases. */
static int32_t *lap_word(Ship *ship, int32_t slot)
{
    switch (slot) {
    case 0: case 1: case 2: case 3: case 4: return &ship->lap_times[slot];
    case 5: return &ship->completed_lap_time;
    case 6: return &ship->timer;
    case 7: return &ship->race_time;
    case 8: return &ship->phase0;
    default: abort();
    }
}

/* Racer+0x350[lap]: -4..-1 hit f34c's high bytes, which the caller then
 * overwrites with 1; 8..11 hit lap_mark_flash_timer's little-endian bytes. */
static void lap_mark(Racer *racer, int32_t slot)
{
    if (slot >= -4 && slot < 0) return;
    if (slot >= 0 && slot < 8) racer->lap_best_marks[slot] = 1;
    else if (slot >= 8 && slot < 12) {
        unsigned shift = (unsigned)(slot - 8) * 8u;
        racer->lap_mark_flash_timer = (int32_t)(((uint32_t)racer->lap_mark_flash_timer & ~(0xffu << shift)) | (1u << shift));
    } else abort();
}

void ship_race_timing(Ship *ships, ShipRaceTiming *ctx, int32_t marker_count)
{
    ctx->clock = ship_controller_clock(ctx->poll, ctx->frame) / 10;
    const CountdownState *state = ctx->countdown;
    if (state->halt == 1 && state->run_on == 0) {
        ctx->previous_clock = ctx->clock;
        ctx->delta = 0;
    } else if (ctx->previous_clock == 0) {
        ctx->delta = 0;
        ctx->auxiliary_clock = 0;
        ctx->previous_clock = ctx->clock;
    } else if (ctx->ticks >= 0) {
        ctx->delta = (int32_t)((uint32_t)ctx->speed_scale * 2u);
        ctx->ticks = (int32_t)((uint32_t)ctx->ticks + (uint32_t)ctx->delta);
    }
    if ((int32_t)((uint32_t)ctx->clock - (uint32_t)ctx->pulse_clock) >= 21) {
        ctx->pulse_clock = ctx->clock;
        if ((uint32_t)ctx->viewed >= 15) abort();
        int32_t *display = &ctx->energy_display[ctx->viewed];
        int32_t target = ctx->energy_target[ctx->viewed];
        if (*display < target) *display = (int32_t)((uint32_t)*display + 2u);
        else if (target < *display) *display = (int32_t)((uint32_t)*display - 2u);
    }
    for (int32_t i = 0; i < 15; ++i) {
        Racer *racer = &ctx->racers[i];
        Ship *ship = &ships[i];
        if (ctx->timers[i] > 0) --ctx->timers[i];
        if (racer->pickup_blink_timer > 0) --racer->pickup_blink_timer;
        if (!(ship->flags_ec & 0x8000) && racer->destroyed == 0 && ship->lap_number < ctx->laps + 2) {
            if (!ship->section || ship->section->route < 0 || (size_t)ship->section->route >= ctx->position_count) abort();
            int16_t position = ctx->positions[ship->section->route].pos;
            int16_t delta = (int16_t)((uint16_t)ship->previous_lap_position - (uint16_t)position);
            int32_t half = ctx->positions_per_lap >> 1;
            if (delta > half) {
                if ((int8_t)ship->backward_crossing_debt == 0) {
                    if (ship->lap_number > 0) racer->lap_banner_timer = 256;
                    if (ctx->phase == 7 && ship->lap_number > 0) {
                        if (ctx->disabled_count > 15) abort();
                        if (!ship_racers_disabled(ctx->racers, ctx->wrecks, ctx->disabled_count)) {
                            ++ctx->tallies[i];
                            ++ctx->tallies[15 + i];
                        }
                    } else {
                        const bool timed = ship_racer_type_zero(ctx->racers, i) && ship->lap_number > 0;
                        const int32_t shift = timed && ctx->crossing && !isnan(ctx->crossing[i])
                            ? (int32_t)lround((ctx->crossing[i] - 0.5) * ctx->delta) : 0;
                        if (timed) {
                            int32_t *completed = lap_word(ship, ship->lap_number - 1);
                            *completed = (int32_t)((uint32_t)*completed + (uint32_t)shift);
                            int32_t *total = &ship->completed_lap_time;
                            *total = (int32_t)((uint32_t)*total + (uint32_t)*completed);
                        }
                        ship->lap_number = (int8_t)((uint8_t)ship->lap_number + 1u);
                        if (shift && ship->lap_number < ctx->laps + 1) {
                            int32_t *opened = lap_word(ship, ship->lap_number - 1);
                            *opened = (int32_t)((uint32_t)*opened - (uint32_t)shift);
                        } else if (shift) {
                            ship->race_time = (int32_t)((uint32_t)ship->race_time + (uint32_t)shift);
                        }
                        if (ship_racer_type_zero(ctx->racers, i) && ctx->laps == ship->lap_number) racer->final_lap_flash_timer = 120;
                    }
                    if (marker_count > INT16_MAX) abort();
                    for (int32_t j = 0; j < marker_count; ++j) ctx->markers[j].ship_exclusion_mask &= (int32_t)~(1u << i);
                } else {
                    --ship->backward_crossing_debt;
                }
                ship->flags_ec |= 0x4000;
                if (ship_racer_type_zero(ctx->racers, i)) {
                    if (racer->f34c != 0) {
                        racer->lap_mark_flash_timer = 120;
                        lap_mark(racer, ship->lap_number - 2);
                    }
                    racer->f34c = 1;
                }
            } else if (delta < -half) {
                if (ship_racer_type_zero(ctx->racers, i)) racer->f34c = 0;
                ++ship->backward_crossing_debt;
            }
            int32_t lap = (int16_t)((int32_t)ship->lap_number - (int8_t)ship->backward_crossing_debt);
            if (lap < 0) lap = 0;
            ship->race_progress = (int32_t)((uint32_t)lap * (uint32_t)(int32_t)ctx->positions_per_lap + (uint32_t)(int32_t)position);
            ship->previous_lap_position = position;
        }
        if ((ship_racer_type_zero(ctx->racers, i) || (ctx->phase == 1 && i == ctx->selected)) && racer->destroyed == 0) {
            if (state->started != 0 && (state->halt == 0 || state->run_on != 0)) {
                if (racer->ship_index >= 15) abort();
                Ship *timed = &ships[racer->ship_index];
                if (timed->lap_number < ctx->laps + 1) {
                    timed->race_time = (int32_t)((uint32_t)timed->race_time + (uint32_t)ctx->delta);
                    if (ctx->phase != 7) {
                        int32_t *elapsed = lap_word(timed, (timed->lap_number ? timed->lap_number : 1) - 1);
                        *elapsed = (int32_t)((uint32_t)*elapsed + (uint32_t)ctx->delta);
                    }
                }
            }
            if (!(ship->flags_ec & 0x8000))
                for (unsigned j = 0; j < ctx->ranking_count; ++j) if ((uint16_t)ctx->order[j] >= 15) abort();
            racer->place = (uint8_t)ship_race_place(ships, ctx->racers, ctx->order, ctx->ranking_count, i, ctx->gte);
            ctx->last_place = racer->place;
            if (ship->handler == ctx->player_handler || ship->handler == ctx->rescue_handler ||
                (ship->handler == ctx->ai_handler && ship->autopilot_time_left > 0)) {
                if (racer->checkpoint_time_remaining > 0) {
                    racer->checkpoint_time_remaining = (int16_t)((uint16_t)racer->checkpoint_time_remaining - (uint16_t)ctx->delta);
                    if (racer->checkpoint_time_remaining < 0) racer->checkpoint_time_remaining = 0;
                }
            }
        }
    }
    ctx->previous_clock = ctx->clock;
}
