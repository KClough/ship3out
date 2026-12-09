#ifndef SCENE_H
#define SCENE_H

#include "object_header.h"

typedef struct {
    ObjectHeader *node; /* the native scene entries own model objects */
    u16 reserved; /* 99%: Nonzero when a scene slot is reserved. */
    s16 unknown_06;
} SceneNodeEntry;

#endif
