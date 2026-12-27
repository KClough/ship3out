#ifndef SHIP_HOST_CAPTURE_TYPES_H
#define SHIP_HOST_CAPTURE_TYPES_H

#include "../scene/scene.h"

/* The stress consumer subscribes to the normal incremental stream until
 * it pins one race tick. Stop feeding it, advance the real consumer, then
 * draw the old tick cold and warm. Neither consumer owns the input bytes. */
typedef struct {
    DecodedScene scene;
    uint32_t serial, clock, crc;
    bool done;
} RetainedProbe;

typedef struct {
    unsigned compared, different;
    uint64_t pixels;
} ClassicComparison;

#endif
