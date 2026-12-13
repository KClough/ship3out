#ifndef SECTION_MARKER_H
#define SECTION_MARKER_H

#include <psyz/types.h>
#include "track.h"

typedef struct {
    Section *section; /* 0x00: section the following fields describe */
    s16 flags;        /* 0x04 */
    s16 angle;        /* 0x06 */
    s32 respawn_timer; /* 99%: Signed respawn timer; negative keeps the pickup unavailable. */
    s32 ship_exclusion_mask; /* 99%: Per-ship exclusion bits tested before pickup collection. */
} SectionMarker;

extern SectionMarker *DAT_801d74b4;

#endif
