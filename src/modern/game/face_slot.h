#ifndef FACE_SLOT_H
#define FACE_SLOT_H

#include <psyz/types.h>

/* One of the 24 six-byte face slots loaded by FUN_801121f0; DAT_801d74b8
 * holds them as four groups of six, one group per speed class. */
typedef struct {
    s16 face;
    s16 count;
    s16 unknown_04;
} FaceSlot;

#endif
