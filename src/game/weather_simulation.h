/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_WEATHER_SIMULATION_H
#define SHIP_GAME_WEATHER_SIMULATION_H
#include <libgte.h>
#include "lane_table.h"
#include "view.h"
#include "heap_blk.h"
#include "wipe/gte.h"
#include <stdint.h>
#ifndef SHIP_NO_DISPLAY
#include <libgpu.h>
#endif

typedef struct {
    LaneTable state;
#ifndef SHIP_NO_DISPLAY
    TILE *tiles;
    TILE_1 *dots;
#endif
} ShipWeatherStorage;

/* 8013ed60. Bounded next-link searches for routes 90/236, real native heap,
 * lane construction and RNG. Heap must fit; previous allocations stay owned
 * by the caller until teardown. All builds draw 416 tile heights after lane
 * construction. Display builds own 416 TILEs and 402 TILE_1s (400 initialized);
 * bank strides are 200. Approved G-only exception: omit the inherited-register
 * RGB stores to dots; retain backing RGB until draw supplies it. No clearing,
 * native defaults, original ABI emulation or production PAL scheduling. */
void ship_weather_init(ShipWeatherStorage *, heap_blk *, uint32_t *random_state,
                       const Circuit *, Gte *);

/* 8013f40c. Scan from section->face to the first flag-1 face; valid backing
 * contains that face and its point indices. Wrapped point0-point3 direction,
 * actual SDK VectorNormal in the caller's GTE; out.pad survives. */
void ship_weather_direction(const Circuit *, const Section *, VECTOR *out,
                             int32_t *height, Gte *);
/* 8013f1ec. Live lane/row/column (0..1/0..29/0..11), native Section owner,
 * six ordered RNG draws. Explicit LE writes at point bytes 0..1 and 4..15;
 * all other bytes survive. No host pointer is encoded in point data. */
void ship_weather_point_respawn(LaneTable *, uint32_t *random_state,
                                unsigned lane, unsigned row, unsigned column);
/* 8013f014. lane_count <=2, each start has 30 readable next-linked sections.
 * Real native heap, 31 LaneSlots per allocation (30 initialized, spare row
 * retained), native pointer-width stride/alignment and actual direction/spawn
 * helpers. Does not initialize the weather GPU pools or schedule PAL updates.
 * Other lane metadata, scaled[3], pads and point fields survive. */
void ship_weather_lanes_init(LaneTable *, heap_blk *, uint32_t *random_state,
                             const Circuit *, Gte *);
/* 8013f584. One original update, not a PAL scheduler. lane_count <=2;
 * all live lanes own 30 rows and native Section links. Visibility is wrapped
 * section-position + view xyz in [-16384,16383]. Invisible points survive;
 * visible points move only below height, decrement LE u16 life and respawn
 * only on 1->0, in lane/row/column order. Other backing bytes survive. */
void ship_weather_update(LaneTable *, uint32_t *random_state, const ViewObject *);
#endif
