/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
#include "heap.h"
#include <string.h>
void ship_effect_debris_init(ShipDebrisEffects *effects, heap_blk *heap)
{
    effects->debris.mask = SCENE_DEBRIS_COUNT - 1;
    effects->debris.index = 0;
    effects->debris.walls = effects->walls;
#ifndef SHIP_NO_DISPLAY
    effects->lines = ship_heap_alloc_rear(heap, SCENE_DEBRIS_COUNT * 3 * sizeof *effects->lines);
    for (unsigned i = 0; i < (SCENE_DEBRIS_COUNT - 1) * 3; ++i) {
        setLineG2(&effects->lines[i]);
        setSemiTrans(&effects->lines[i], 1);
    }
#endif
    effects->debris.records = ship_heap_alloc_rear(heap, SCENE_DEBRIS_COUNT * sizeof *effects->debris.records);
    for (unsigned i = 0; i < SCENE_DEBRIS_COUNT; ++i) {
        effects->debris.records[i].lifecycle[2] = 4;
        effects->debris.records[i].lifecycle[0] = 0;
        effects->walls[i].point = NULL;
    }
    memset(effects->debris.lifetimes, 0, sizeof effects->debris.lifetimes);
    if (effects->trails_enabled) {
        effects->trails.mask = SCENE_DEBRIS_TRAILS - 1;
        effects->trails.index = 0;
#ifndef SHIP_NO_DISPLAY
        effects->trail_lines = ship_heap_alloc_rear(heap, SCENE_DEBRIS_TRAILS * 3 * sizeof *effects->trail_lines);
        for (unsigned i = 0; i < (SCENE_DEBRIS_TRAILS - 1) * 3; ++i) {
            setLineG4(&effects->trail_lines[i]);
            setSemiTrans(&effects->trail_lines[i], 1);
        }
#endif
        effects->trails.records = ship_heap_alloc_rear(heap, SCENE_DEBRIS_TRAILS * 2 * sizeof *effects->trails.records);
        for (unsigned i = 0; i < (SCENE_DEBRIS_TRAILS - 1) * 2; ++i) {
            effects->trails.records[i].lifecycle[2] = 4;
            effects->trails.records[i].lifecycle[0] = 0;
        }
        memset(effects->trails.lifetimes, 0, sizeof effects->trails.lifetimes);
    }
}
