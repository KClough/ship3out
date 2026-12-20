/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_PRESENTATION_TRAILS_H
#define SHIP_PRESENTATION_TRAILS_H

#include <stdbool.h>
#include "racer.h"

/* A view's ribbon and exhaust source. Consume before the next view; desktop
 * scenes and native DMA retain the emitted values, not this workspace. */
typedef struct {
    int32_t section, volume, rate, limit;
    uint8_t cls;
    bool eligible, mesh, exhaust, tips, near, road, glow;
} ShipTrailEmitter;

typedef struct {
    ShipTrailEmitter emitters[15];
#ifdef SHIP_PSX
    /* Both GPU pictures consume these rings before the next insertion. */
    const RacerResetBlock *engines, *tips[2];
#else
    RacerResetBlock engines[15], tips[2];
#endif
    uint32_t seed;
    int32_t fade, count;
    uint8_t player, page;
    bool active, oriented, replay, playback, glow_view, destroyed;
    bool sparks, starting, countdown_camera;
} ShipTrailFrame;

#endif
