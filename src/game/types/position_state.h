#ifndef POSITION_STATE_H
#define POSITION_STATE_H

#include <libgte.h>
#include "track.h"

typedef struct {
    u8 retail_quad_scratch[0x42c]; /* 99%: Scratch holding retail textured-quad banks; native does not build them. */
    SVECTOR normal;
    /* 3x3 grid over a face edge: rows at full, half and zero scale along
       the normal; columns at point[2], the edge midpoint and point[1]. */
    VECTOR grid[9];
    s16 grid_short[9][3];
    /* 0x4fa: first halfword of the gate grid's spilled tenth triple. */
    s16 grid_spill;
    TrackVector target;
    u8 unknown_508[0xc];
    s32 activity_counter; /* 90%: Counter decays per update and rises during gate interaction. */
    s32 full_scale;
    s32 scale;
    u8 texture_indices_or_position_base[4]; /* 98%: Retail packet texture indices; native model position base. */
    u8 flags;
} Position;

extern Position DAT_801e9818;

#endif
