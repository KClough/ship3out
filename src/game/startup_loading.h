/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_STARTUP_LOADING_H
#define SHIP_GAME_STARTUP_LOADING_H
#include "frame.h"
#include "roster_entry.h"
#include "texture_store.h"
#include "sound_engine.h"

/* 800ee818 / 800ee8c8: blank and clear both supplied display regions. */
void ship_movie_clear(const RECT rectangles[2]);
void ship_startup_clear(const RECT rectangles[2]);
/* 800f4c40: four bit-plane CLUTs at (800,480..483). */
void ship_startup_palettes(ShipFrame *frame);
QuadTextureResource *ship_shadow_descriptor(heap_blk *heap, s16 blend);
/* 80141d6c: pixels are the 32x224 halfwords at retail 8003484c.
 * Retained heap CLUT coordinates and padding are deliberately not reset. */
QuadTextureResource *ship_shadow_texture(heap_blk *heap, ShipFrame *frame,
                                        const void *pixels, s16 blend);
typedef struct {
    heap_blk *temp, *main, **active;
    const Ship *ships;
    Racer *racers; /* Sixteen rows, including the spare row. */
    RosterEntry *setup;
    u8 link_status;
    s32 primary, secondary;
    u16 *texture_count;
    const u16 *texture_end;
    ShipSoundState *sound;
    ShipSoundSpatial *spatial;
    ShipSoundGeometry *geometry;
    ShipSoundEngine *engine;
} ShipRaceUnload;
/* 80124954: preserve same-class selection when a secondary racer exists, release
 * temp, restart menu sound, clear all sixteen input-edge rows and restore textures. */
void ship_race_unload(ShipRaceUnload *state);
#endif
