#ifndef DEBRIS_H
#define DEBRIS_H

#include <psyz/types.h>

typedef struct {
    s32 position[3];
    s32 position_pad; /* 98%: Retained word after position XYZ. */
    s32 velocity[3];
    s32 velocity_pad; /* 98%: Retained word after velocity XYZ. */
    u8 head_rgb[3]; /* Trail red also stores the owner ship index. */
    u8 head_color_high; /* 99%: Packed head colour high byte; copied to draw scratch. */
    u8 tail_rgb[3];
    u8 tail_color_high; /* 98%: Spark fade CODE byte; trails retain and copy it. */
    s32 fade_span_or_direction;
    u8 lifecycle[3];
    u8 lifecycle_pad; /* 98%: Retained byte after active, life and kind. */
} DebrisRecord;

typedef struct {
    s32 mask;
    s32 index;
    s32 unknown_08;
    DebrisRecord *records;
    struct ShipDebrisWall *walls; /* native presentation only */
    u16 lifetimes[128];          /* generation of each native presentation slot */
} DebrisRing;

typedef struct {
    s32 mask;
    s32 index;
    DebrisRecord *records;
    u16 lifetimes[32];           /* one generation per pair of records */
} DebrisTrailRing;

#endif
