#ifndef PLAYER_SLOTS_H
#define PLAYER_SLOTS_H

#include <psyz/types.h>

typedef struct {
    s32 ship[4];
    s32 cls[4];
} PlayerSlots;

extern PlayerSlots DAT_801d1b58;

#endif
