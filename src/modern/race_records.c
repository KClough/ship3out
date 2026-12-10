/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_finish.h"
#include "ship_abort.h"
#include <string.h>

void ship_race_records(const ShipRaceRecords *ctx, int32_t index)
{
    if (!ctx || !ctx->setup)
        abort();
    const int32_t speed = (int8_t)ctx->setup->speed_class;
    const int32_t track = ctx->setup->track_id - 1;
    const unsigned kind = ctx->mode == 1 || (ctx->mode == 8 && ctx->challenge_kind == 2);
    if (speed < 0 || speed >= 4 || track < 0 || track >= 22 ||
        index < 0 || index >= 15 || !ctx->ships || !ctx->profile)
        abort();
    const Ship *ship = &ctx->ships[index];
    RecordEntry *total = &ctx->profile->records[kind][track][0][speed];
    if ((uint32_t)ship->race_time < total->time) {
        total->time = (uint32_t)ship->race_time;
        total->ship_class = ship->cls;
        if (!ctx->entry)
            abort();
        ctx->entry->entry.pending[1] = 1;
    }
    int32_t minimum = 0xffff;
    for (unsigned i = 0; i < ctx->laps; ++i) {
        int32_t value;
        /* Retail's f8 array continues through these four scalar owners. */
        switch (i) {
        case 0: case 1: case 2: case 3: case 4: value = ship->lap_times[i]; break;
        case 5: value = ship->completed_lap_time; break;
        case 6: value = ship->timer; break;
        case 7: value = ship->race_time; break;
        case 8: value = ship->phase0; break;
        default: abort();
        }
        if (value < minimum)
            minimum = value;
    }
    RecordEntry *lap = &ctx->profile->records[kind][track][1][speed];
    if ((uint32_t)minimum < lap->time) {
        lap->time = (uint32_t)minimum;
        lap->ship_class = ship->cls;
        if (!ctx->entry)
            abort();
        ctx->entry->entry.pending[0] = 1;
    }
    if (!ctx->entry)
        abort();
    CodeState *entry = ctx->entry;
    entry->name_entry_ticks = 0;
    entry->name_entry_phase = 0;
    entry->character_count = 0;
    entry->alphabet_index = 0;
    entry->medal_index = 0;
    if (entry->entry.any) {
        memset(entry, 0, 8);
        const char *name = index == ctx->primary ? ctx->setup->local_p1_name :
                           index == ctx->secondary ? ctx->setup->local_p2_name :
                           index == ctx->third ? ctx->setup->remote_p1_name : ctx->setup->remote_p2_name;
        memcpy(entry->flags, name, 8);
        entry->character_count = 0;
        entry->alphabet_index = entry->flags[0];
    }
}
