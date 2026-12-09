/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"
#include "heap.h"
#include <string.h>
void ship_effect_debris_init(ShipDebrisEffects *effects, heap_blk *heap)
{
    effects->debris.mask = 127;
    effects->debris.index = 0;
    effects->debris.walls = effects->walls;
    effects->lines = ship_heap_alloc_rear(heap, 128 * 3 * sizeof *effects->lines);
    for (unsigned i = 0; i < 127 * 3; ++i) {
        setLineG2(&effects->lines[i]);
        setSemiTrans(&effects->lines[i], 1);
    }
    effects->debris.records = ship_heap_alloc_rear(heap, 128 * sizeof *effects->debris.records);
    for (unsigned i = 0; i < 128; ++i) {
        effects->debris.records[i].lifecycle[2] = 4;
        effects->debris.records[i].lifecycle[0] = 0;
        effects->walls[i].point = NULL;
    }
    memset(effects->debris.lifetimes, 0, sizeof effects->debris.lifetimes);
    effects->debris.unknown_08 = 0;
    if (effects->trails_enabled) {
        effects->trails.mask = 31;
        effects->trails.index = 0;
        effects->trail_lines = ship_heap_alloc_rear(heap, 32 * 3 * sizeof *effects->trail_lines);
        for (unsigned i = 0; i < 31 * 3; ++i) {
            setLineG4(&effects->trail_lines[i]);
            setSemiTrans(&effects->trail_lines[i], 1);
        }
        effects->trails.records = ship_heap_alloc_rear(heap, 32 * 2 * sizeof *effects->trails.records);
        for (unsigned i = 0; i < 31 * 2; ++i) {
            effects->trails.records[i].lifecycle[2] = 4;
            effects->trails.records[i].lifecycle[0] = 0;
        }
        memset(effects->trails.lifetimes, 0, sizeof effects->trails.lifetimes);
    }
}
