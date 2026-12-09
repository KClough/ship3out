#ifndef CHALLENGE_RESULT_H
#define CHALLENGE_RESULT_H

#include <psyz/types.h>

typedef struct {
    u8 kind;
    u8 slot;
    u8 unknown_02[0x0f];
    u8 track;
    u8 speed_class;
    u8 player_ship;
    u8 laps;
    u8 count;
    u8 score[3];
    u8 place[3];
    u16 time[3];
    u16 result;
} ChallengeResult;

typedef struct {
    s32 grade[3];
} ChallengeGrades;

extern const ChallengeGrades DAT_8016cf9c;
extern ChallengeResult DAT_8018ad40;

#endif
