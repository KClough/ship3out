#ifndef CHALLENGE_SETTINGS_H
#define CHALLENGE_SETTINGS_H

#include <psyz/types.h>

/* One challenge-mode race setup: the series entry, its track, speed class
 * and default ship, the lap count, the number of scoring places and the
 * per-place score, starting place and time limit of FUN_800fd484's
 * challenge configuration, indexed [series][kind][slot]. */
typedef struct {
    u8 unknown_00;
    u8 track;
    u8 speed_class;
    u8 player_ship;
    u8 laps;
    u8 count;
    u8 score[3];
    u8 place[3];
    s16 time[3];
} ChallengeSettings;

#endif
