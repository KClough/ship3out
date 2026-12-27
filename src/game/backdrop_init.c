/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "backdrop_storage.h"
#include "backdrop_simulation.h"
#include "event_scene.h"
#include "effects.h"
#include "heap.h"
#ifdef SHIP_DS3D
#include "../ds3d.h"
#endif
void ship_backdrop_init(ShipBackdropStorage *storage, heap_blk *heap, uint32_t *random_state,
                        ObjectHeader *head, const EventScript *scripts, int16_t count, Gte *gte)
{
    BackdropState *state = &storage->state;
    storage->lifetimes = (ShipBackdropLifetimes){0};
    state->sprite_count = 64; state->object_count = 9;
    state->tile_count = 256; state->poly_count = 36;
    state->group_count = 0; state->unknown_18 = 0;
#ifndef SHIP_NO_DISPLAY
    storage->tiles = ship_heap_alloc_rear(heap, 514 * sizeof *storage->tiles);
    storage->quads = ship_heap_alloc_rear(heap, 74 * sizeof *storage->quads);
#endif
    for (unsigned i = 0; i < 512; ++i) {
        int32_t value = 255;
        if ((ship_effect_random(random_state) & 7) == 4) {
            value = ship_effect_random(random_state) & 255;
        }
        int32_t width = (ship_effect_random(random_state) & 1) + 2;
        width += ship_effect_random(random_state) & 1;
        int32_t height = (ship_effect_random(random_state) & 1) + 1;
        height += ship_effect_random(random_state) & 1;
#ifdef SHIP_NO_DISPLAY
        (void)value;
        (void)width;
        (void)height;
#else
        TILE *tile = &storage->tiles[i];
        setRGB0(tile, (48 * value) >> 8, (48 * value) >> 8, (96 * value) >> 8);
        tile->w = width;
        tile->h = height;
        setTile(tile); setSemiTrans(tile, 1);
#ifdef SHIP_DS3D
        setcode(tile, DS3D_ADD_TILE);
#endif
#endif
    }
#ifndef SHIP_NO_DISPLAY
    for (unsigned i = 0; i < 72; ++i) {
        POLY_G4 *quad = &storage->quads[i];
        setRGB0(quad, 48, 48, 96); setRGB1(quad, 48, 48, 96);
        setRGB2(quad, 0, 0, 0); setRGB3(quad, 0, 0, 0);
        setPolyG4(quad); setSemiTrans(quad, 1);
    }
#endif
    for (unsigned group = 0; group < 4; ++group) state->flags[group] = 0;
    ship_effect_fountains_register(state, scripts, count);
    for (int32_t group = 0; group < state->group_count; ++group) {
        state->sprites[group] = ship_heap_alloc_rear(heap, 65 * sizeof *state->sprites[group]);
        for (unsigned i = 0; i < 64; ++i) {
            ship_backdrop_sprite_respawn(state, random_state, (unsigned)group, i);
            state->sprites[group][i].life = (ship_effect_random(random_state) & 31) + 1;
        }
        state->objects[group] = ship_heap_alloc_rear(heap, 10 * sizeof *state->objects[group]);
        for (unsigned i = 0; i < 9; ++i) {
            state->objects[group][i].variant = i % 3;
            ship_backdrop_object_respawn(state, random_state, (unsigned)group, i);
        }
    }
    ship_backdrop_bounds(&storage->bounds, head, gte);
}
