/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "weather_simulation.h"
#include "effects.h"
#include "heap.h"

void ship_weather_init(ShipWeatherStorage *storage, heap_blk *heap, uint32_t *random_state,
                       const Circuit *circuit, Gte *gte)
{
    LaneTable *table = &storage->state;
    static const int16_t routes[] = {90, 236};
    for (unsigned lane = 0; lane < 2; ++lane) {
        Section *section = circuit->sections;
        for (int32_t visited = 0; visited < circuit->section_count && section->route != routes[lane]; ++visited)
            section = section->next;
        table->start[lane] = section;
    }
    table->lane_count = 2;
    table->params[0] = 720;
    table->params[1] = 200;
    table->params[2] = 200;
#ifndef SHIP_NO_DISPLAY
    storage->tiles = ship_heap_alloc_rear(heap, 416 * sizeof *storage->tiles);
    storage->dots = ship_heap_alloc_rear(heap, 402 * sizeof *storage->dots);
#endif
    ship_weather_lanes_init(table, heap, random_state, circuit, gte);
    for (unsigned i = 0; i < 416; ++i) {
        const int32_t height = (ship_effect_random(random_state) & 1) + 1;
#ifdef SHIP_NO_DISPLAY
        (void)height;
#else
        TILE *tile = &storage->tiles[i];
        tile->w = 2;
        tile->h = height;
        setTile(tile);
        setSemiTrans(tile, 1);
#endif
    }
#ifndef SHIP_NO_DISPLAY
    for (unsigned i = 0; i < 400; ++i) {
        TILE_1 *dot = &storage->dots[i];
        setTile1(dot);
        setSemiTrans(dot, 1);
        /* RGB is supplied by the renderer, not inherited CPU registers. */
    }
#endif
}
