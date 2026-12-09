/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_finish.h"
#include "ship_geometry.h"
#include "racer_effects.h"
#include "ship_abort.h"

static int16_t entrant(const ShipRacePoints *in, unsigned row)
{
    if (!in->order) abort();
    int16_t index = in->order[row];
    if (index < 0 || index >= 15) abort();
    return index;
}

static uint8_t *league_byte(const ShipRacePoints *in, size_t offset)
{
    if (!in->league || offset >= in->league_bytes) abort();
    return &in->league[offset];
}

void ship_race_points(const ShipRacePoints *in, Gte *gte)
{
    if (!in) abort();
    for (unsigned row = 0; row < in->count; ++row) {
        int16_t index = entrant(in, row);
        if (!in->racers) abort();
        if (in->racers[index].destroyed == 0) {
            if (!in->ships) abort();
            in->racers[index].place = (uint8_t)ship_race_place(in->ships, in->racers,
                in->order, in->count, index, gte);
        }
    }
    for (unsigned row = 0; row < in->count; ++row) {
        int16_t index = entrant(in, row);
        if (!in->ships) abort();
        in->ships[index].flags &= ~UINT32_C(0x40);
        if (!in->racers) abort();
        if (!ship_racer_type_zero(in->racers, index) || in->mode == 6) {
            unsigned amount;
            switch ((int8_t)in->racers[index].place) {
            case 1: amount = 10; break;
            case 2: amount = 6; break;
            case 3: amount = 4; break;
            case 4: amount = 3; break;
            case 5: amount = 2; break;
            case 6: amount = 1; break;
            default: amount = 0; break;
            }
            unsigned ship_index = in->racers[index].ship_index;
            if (ship_index >= 15) abort();
            if (in->ships[ship_index].flags_ec & 0x8000) amount = 0;
            uint8_t *total = league_byte(in, (size_t)index);
            *total = (uint8_t)(*total + amount);
            *league_byte(in, (size_t)index + 15) = (uint8_t)amount;
            *league_byte(in, (size_t)in->round + (size_t)index * 8 + 0x2d) = (uint8_t)amount;
        }
    }
}
