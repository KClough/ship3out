#ifndef PLAYER_PROFILE_H
#define PLAYER_PROFILE_H

#include <psyz/types.h>

typedef struct {
    u8 name[9];
    u8 name_pad[3]; /* 90%: Retained bytes between the nine-byte name and time. */
    u32 time;
    u8 ship_class;
    u8 craft_tail[3]; /* 85%: Retained bytes after the craft class. */
} RecordEntry;

/* Best championship result per class and craft: name, per-round points,
   total points and finishing time. */
typedef struct {
    char name[9];
    u8 rounds[8];
    u8 points;
    u8 time_pad[2]; /* 90%: Retained bytes before the 32-bit finishing time. */
    s32 time;
} BestRound;

/* One 0x28-byte unlock row per craft class: two mode flags, one flag per
   track, then two groups of eight. */
typedef struct {
    u8 modes[2];
    u8 tracks[22];
    u8 groups[2][8];
} UnlockRow;

typedef struct {
    RecordEntry records[2][22][2][4];
    u8 race_awards[22][4][8];
    union {
        u8 slots[4][0x28];
        UnlockRow rows[4];
        struct {
            u8 preceding_unlocks[0x68];
            u8 groups[2][8];
            u8 final_unlock_row[0x28];
        } special;
    } unlocks;
    u8 challenge_results[2][4][8]; /* 94%: Challenge result cells indexed by mode, category and slot. */
    u8 challenge_unlock_lead; /* 98%: First leading flag of the Challenge unlock rows; not read by the menu. */
    u8 challenge_unlocks[2][4][9]; /* 94%: Two groups of Challenge menu availability cells. */
    u8 championship_results_tail[0x1ff]; /* Bank starts one byte earlier; the prototype Challenge menu reads from here. */
    u8 trial_unlocks[2][4][9]; /* 94%: Byte zero of each class cell enables that Trial menu entry. */
    BestRound best[4][4];
} PlayerProfile;

extern PlayerProfile player_profile; /* Retail: DAT_80188a10. */

#endif
