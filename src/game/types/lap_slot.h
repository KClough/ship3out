#ifndef LAP_SLOT_H
#define LAP_SLOT_H

#include <psyz/types.h>

/* Track position of one ship, indexed by Ship.lap_slot. */
typedef struct {
    s16 pos;
    u8 position_pad[2]; /* 98%: Retained bytes between the route position and XYZ. */
    s32 x; /* x/y/z: first vertex of the section's first face with flag 1 */
    s32 y;
    s32 z;
} LapSlot;

extern LapSlot DAT_80194b98[];
extern s16 DAT_801cd9a0; /* positions per lap: pos differences wrap by this */

#endif
