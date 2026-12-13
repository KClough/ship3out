#ifndef CODE_STATE_H
#define CODE_STATE_H

#include <psyz/types.h>

typedef struct {
    u8 edit_indices[9];
    u8 flags[9];
    u8 p1_name_indices[9];
    u8 p2_name_indices[9];
    s32 alphabet_index;
    s32 character_count; /* Entered character count, up to eight. */
    s32 confirm_selected; /* Nonzero while the confirmation prompt is selected. */
    /* Pending name entries: pending[0] for records[..][1], pending[1] for
     * records[..][0]; `any` tests both. */
    union {
        u16 any;
        u8 pending[2];
    } entry;
    u8 medal_index;
    u8 unknown_33;
    s32 name_entry_ticks;
    s32 name_entry_phase; /* 95%: Toggles every 17 name-entry updates; no native reader identified. */
} CodeState;

extern CodeState frontend_code_state;

#endif
