#ifndef QUAD_RECORD_H
#define QUAD_RECORD_H

#include <psyz/types.h>

struct TrackObject;

/* World billboard: the first 24 bytes are scalar projection input. */
typedef struct {
    s32 pos[3];
    u16 unk0c;
    u16 unk0e;
    u16 flags;
    s16 unk12;
    u8 unk14;
    u8 unk15;
    u8 unk16;
    u8 unk17;
    const struct TrackObject *owner;
} QuadRecord;

#endif
