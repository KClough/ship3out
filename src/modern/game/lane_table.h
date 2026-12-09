#ifndef LANE_TABLE_H
#define LANE_TABLE_H

#include <libgte.h>
#include "track.h"

/* 0x150-byte slot: 30 per lane, 0x28b0-byte block per lane. */
typedef struct {
    s32 scaled[4];
    VECTOR pos;
    Section *section;
    u8 section_tail[4]; /* 98%: Retained word after the section pointer; no known weather access. */
    s32 height;
    u8 particles[0x120];
    u8 in_view_range;
    u8 view_range_pad[3]; /* 99%: Retained bytes after the range flag, to the next slot boundary. */
} LaneSlot;

/* DAT_801e1b24; FUN_8013ed60 sets params to 720/200/200 and lane_count 2. */
typedef struct {
    s32 params[3];
    s32 lane_count;
    s32 unknown_10;
    LaneSlot *slots[2];
    Section *start[2];
} LaneTable;

extern LaneTable DAT_801e1b24;

#endif
