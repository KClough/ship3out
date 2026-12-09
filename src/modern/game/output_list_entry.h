#ifndef OUTPUT_LIST_ENTRY_H
#define OUTPUT_LIST_ENTRY_H

#include "track.h"

typedef struct {
    s32 position[3];
    u8 position_pad[4];
    s16 velocity[3];
    u8 velocity_pad[2]; /* 98%: Fourth halfword of the SVECTOR-sized velocity slot. */
    s16 rotation[3];
    u8 rotation_pad[2]; /* 98%: Fourth halfword of the SVECTOR-sized rotation slot. */
    Section *section;
    s32 lifetime;
    u8 kind;
    u8 reuse_locked;
    u8 color[3];
    u8 fade_parameters[3]; /* 98%: Intensity, per-update decay, and kind-6 mode. */
} OutputListEntry;

#endif
