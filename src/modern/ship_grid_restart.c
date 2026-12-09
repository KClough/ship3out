/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_construction.h"
#include "race_selection.h"
#include "ship_abort.h"

void ship_grid_restart(ShipRaceConstruction *state, int32_t index)
{
    if (state->count > 16 || !state->start) abort();
    Section *sections[16];
    uint8_t alternate[16];
    Section *section = state->start->prev;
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
    unsigned slot = 0;
    while (slot < state->count && state->order[slot] != index) ++slot;
    if (slot == state->count &&
        !(state->race_mode == 1 && state->count == 1)) abort();
    ship_grid_place(state, index, sections[slot], alternate[slot], slot);
    state->ships[index].timer = 0;
}
