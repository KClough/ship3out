/* Race state shared with the frontend. Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_SESSION_H
#define SHIP_GAME_RACE_SESSION_H
#include "records_screen.h"
#include "time_trial.h"

typedef struct {
    ShipTrial trial;
    ShipResultNotes notes;       /* 80173410..20 */
    char player_names[12][9];    /* 80173424 */
    int32_t quit;                /* 801757a8 */
    uint32_t menu_tap;
    int8_t menu_input;           /* 801d284c */
    uint8_t input_pending;       /* 80175ce4 */
    int8_t input_latched;        /* 80175ce5 */
    uint8_t attract_shown;       /* 80173ab4 */
    uint8_t result_pending;      /* 80175785 */
    uint8_t special_reward;      /* 80175ebc */
} ShipRaceSession;
#endif
