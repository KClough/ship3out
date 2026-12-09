/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "weather_simulation.h"
#include "heap.h"
void ship_weather_lanes_init(LaneTable *table, heap_blk *heap, uint32_t *random_state,
                             const Circuit *circuit, Gte *gte)
{
    for (int32_t lane = 0; lane < table->lane_count; ++lane) {
        table->slots[lane] = ship_heap_alloc_rear(heap, 31 * sizeof *table->slots[lane]);
        Section *section = table->start[lane];
        for (unsigned row = 0; row < 30; ++row) {
            LaneSlot *slot = &table->slots[lane][row];
            slot->in_view_range = 0;
            slot->section = section;
            ship_weather_direction(circuit, section, &slot->pos, &slot->height, gte);
            slot->scaled[0] = (int32_t)((uint32_t)slot->pos.vx * 6u) >> 8;
            slot->scaled[1] = ((int32_t)((uint32_t)slot->pos.vy * 6u) >> 8) + 16;
            slot->scaled[2] = (int32_t)((uint32_t)slot->pos.vz * 6u) >> 8;
            for (unsigned column = 0; column < 12; ++column)
                ship_weather_point_respawn(table, random_state, (unsigned)lane, row, column);
            section = section->next;
        }
    }
}
