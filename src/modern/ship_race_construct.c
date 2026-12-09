/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_construction.h"
#include "race_selection.h"
#include "racer_effects.h"
#include "ship_abort.h"

void ship_race_construct(ShipRaceConstruction *state)
{
    if (state->count > 16) abort();
    for (unsigned i = 0; i < state->count; ++i) state->order[i] = state->entrants[i];
    if (state->participant_mode != 2) {
        if ((uint32_t)state->primary >= 15) abort();
        unsigned j = 0;
        for (unsigned i = 0; i < 15; ++i) {
            state->ships[i].flags_ec = 0x8000;
            state->ships[state->primary].flags_ec = j == 0 ? 0x40 : j == 1 ? 0x20 : 0x10;
            if (++j == 3) j = 0;
        }
    }
    if (!state->start) abort();
    Section *section = state->start->prev;
    Section *sections[16];
    uint8_t alternate[16];
    bool compact = ship_track_alternate(state->track);
    unsigned side = compact ? 1 : 0;
    for (unsigned i = 0; i < state->count; ++i) {
        if (!section) abort();
        sections[i] = section;
        section = section->prev;
        if (!compact || side == 1) {
            if (!section) abort();
            section = section->prev;
        }
        alternate[i] = side;
        side ^= 1;
    }
    if (state->race_mode == 1 && state->count) {
        sections[1] = sections[0];
        alternate[1] = alternate[0];
    }
    for (unsigned i = 0; i < 15; ++i) {
        state->ships[i].grid_participant = 0;
        state->ships[i].flags = 0;
        state->ships[i].view_mask = 0;
        state->ships[i].ship_index = i;
    }
    for (unsigned i = 0; i < state->count; ++i) {
        int32_t index = state->order[i];
        ship_grid_place(state, index, sections[i], alternate[i], i);
        Ship *ship = &state->ships[index];
        unsigned cls = ship->cls;
        if (cls >= 8 || state->speed_mode < 0 || state->speed_mode >= 4 || !state->tuning) abort();
        unsigned row = (uint8_t)state->speed_mode;
        const ShipRaceTuning *tuning = state->tuning;
        ship->speed_cap = tuning->speed_cap[row][cls];
        ship->speed_add = tuning->speed_add[row][cls];
        if (ship_racer_type_zero(state->racers, index)) {
            ship->speed_cap = (uint16_t)(ship->speed_cap * 5 >> 2);
            ship->speed_add = (uint16_t)(ship->speed_add * 6);
        }
        if (state->force_class_one) cls = 1;
        ship->mass = tuning->mass[row][cls];
        ship->base_max_thrust = tuning->max_thrust[row][cls];
        ship->base_drag_divisor = tuning->drag_divisor[row][cls];
        ship->steering_response = tuning->steering_gain[row][cls];
        ship->yaw_rate_limit = tuning->yaw_rate_limit[row][cls];
        ship->ground_response_divisor = tuning->ground_response_divisor[row][cls];
        if (!state->force_class_one && state->boosted_handling) {
            ship->base_drag_divisor = (int16_t)(ship->base_drag_divisor * 5) >> 2;
            ship->ground_response_divisor = (int16_t)(ship->ground_response_divisor * 3) >> 1;
        }
        ship->steering_response = (int16_t)(ship->steering_response * 77 >> 6);
        ship->yaw_rate_limit = (int16_t)(ship->yaw_rate_limit * 77 >> 6);
        if (i < 2 && state->race_mode != 1)
            ship->speed_cap = (uint16_t)(ship->speed_cap + state->speed_mode * 30);
        if (state->race_mode != 1) ship_grid_boost(state, i, index);
    }
    state->active_count = 0;
    for (unsigned i = 0; i < 15; ++i) {
        Ship *ship = &state->ships[i];
        if (!(ship->flags_ec & 0x8000)) {
            if (ship->lap_slot < 0 || ship->lap_slot >= state->circuit->section_count) abort();
            state->active[state->active_count++] = (ShipListEntry){
                .lap_position = state->laps[ship->lap_slot].pos, .ship_index = i};
        }
    }
}
