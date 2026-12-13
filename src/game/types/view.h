#ifndef VIEW_H
#define VIEW_H

#include <libgte.h>
#include "track.h"

typedef struct {
    u8 local_basis_bytes[0x14]; /* 98%: Overlays the local 3×3 basis and its padding. */
    s32 x;
    s32 y;
    s32 z;
    u8 cached_transform[0x20];
    s16 transform_dirty;
    u8 dirty_pad[2]; /* 98%: Retained bytes between the dirty flag and rotation link. */
    MATRIX *rotation;
} ViewObject;

typedef struct {
    ViewObject *object;
    Section *section;
    s16 rot[3];
    s16 lag[3];
    u8 flag_1c;
} ViewCamera;

#endif
