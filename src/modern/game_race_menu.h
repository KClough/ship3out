/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_GAME_RACE_MENU_H
#define SHIP_MODERN_GAME_RACE_MENU_H
#include "record_name.h"
#include "progression.h"
#include "standings.h"
#include "challenge_settings.h"

typedef struct {
    int32_t confirmation, selection, course, course_yes;
    int32_t options, statistics, action, page, statistics_page;
    int32_t option; /* 80175f5c: audio setup row, kept between openings */
    uint8_t music, effects, track;
    int16_t challenge_slot, challenge_group;
    int8_t advance_race, advance_challenge, course_state; /* 80175ee4, 80175ee5, 80175f81 */
    uint8_t reward_seen[4];
    Standing standings[15];
    int32_t saved_scores[15];
    ShipNameRepeat name_repeat;
    ShipRecordNameFocus name_focus;
    ShipCourseMenu next_course;
    const uint8_t *codes[15];
    const uint8_t *cursor, *best_mark;
    const char (*speed_names)[8], (*teams)[64];
    const char (*tracks)[8][64];
    const ChallengeSettings (*settings)[4][8];
} ShipGameRaceMenu;
#endif
