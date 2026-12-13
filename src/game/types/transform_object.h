#ifndef TRANSFORM_OBJECT_H
#define TRANSFORM_OBJECT_H

#include <psyz/types.h>

typedef struct TransformObject {
    s16 local_m00;
    s16 local_m01;
    s16 local_m02;
    s16 local_m10;
    s16 local_m11;
    s16 local_m12;
    s16 local_m20;
    s16 local_m21;
    s16 local_m22;
    u8 local_basis_pad[2]; /* 98%: Serialized bytes between the basis and translation. */
    s32 local_tx;
    s32 local_ty;
    s32 local_tz;
    u8 cached_transform[0x20];
    s16 transform_dirty;
    u8 dirty_pad[2]; /* 98%: Serialized bytes between the dirty flag and parent link. */
    struct TransformObject *parent;
    s32 unknown_48;
    s32 unknown_4c;
} TransformObject;

#endif
