/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_construction.h"
#include "racer_effects.h"
#include "ship_abort.h"

void ship_grid_boost(ShipRaceConstruction *state, int16_t level, int16_t index)
{
    if ((uint16_t)index >= 15) abort();
    Ship *ship = &state->ships[index];
    int16_t remaining = (int16_t)(12 - level);
    ship->boost = 0;
    switch (state->speed_mode) {
    case 0: ship->boost = (int16_t)(remaining * (state->track == 13 ? 150 : 60)); break;
    case 1: ship->boost = (int16_t)(remaining * (state->track == 13 ? 100 : 55)); break;
    case 2: ship->boost = (int16_t)(remaining * (state->track == 13 ? 70 : 50)); break;
    case 3: ship->boost = (int16_t)(remaining * 45); break;
    }
    bool type_zero = ship_racer_type_zero(state->racers, index);
    if (type_zero || state->race_mode == 1) ship->boost = 0;
}
