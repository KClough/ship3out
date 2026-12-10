#ifndef SHIP_MODERN_RACE_RESULT_H
#define SHIP_MODERN_RACE_RESULT_H

#include "ship.h"
#include "roster_entry.h"
#include "racer.h"
#include "menu_text.h"

/* Inputs of the race-end text 80126e94/8012714c. */
typedef struct {
    ShipMenuText menu;
    ShipExtendedTextRenderer *extended; /* 8010f3cc / 8010fe24 / 8010f988 */
    const uint8_t *best_mark;           /* 8016e1e0 "P" */
    const uint8_t *cursor;              /* 8016e1e4 "_" */
    int32_t shade;                      /* 80173f9c */
    int32_t clock;                      /* 80173ae0 */
} ShipRaceResult;

/* 80126e94: the finished player's summary for SHIPS[PLAYER]/RACERS[PLAYER]
 * (retail reads DAT_801d7038, which its only caller passes as SHIPS).
 * Message 9 and the place (ship_text_signed) on row 0, message 11 and the
 * total time unknown_114 on row 1, then from row 3 one line per lap: message
 * 6, the lap number 12 pixels after it, the lap time unknown_f8[lap] and,
 * when racer unknown_350[lap] is set, the best mark (mode 10) 15 pixels
 * left of the value column and 5 rows lower. Times use font 16 with fraction
 * font 16, flags 1, the shade as color and mode 0. LAPS is retail
 * DAT_801ce98c[(s8)setup[8]]; above 5 overruns the five lap times and
 * aborts. */
void ship_race_result_finish(const ShipRaceResult *, const Ship *ships, const Racer *racers,
                             int32_t player, uint8_t laps);
/* 8012714c. In link mode 0 with VIEWED (801a5840) unknown_30 set, the
 * player's racer state selects: 1/5 the summary above; 3 message 3, +12,
 * message 6, +6 and the ship's unknown_165 (1 when 0) on row 1; 4 message 4
 * on row 1. States 3 and 4 then draw message 201 on row 2 followed by the
 * cursor while (clock & 63) >= 33; other states draw nothing. Otherwise each
 * live type-zero mode-one racer of 15 with unknown_30 set gets a 256-pixel
 * column from the label column: SETUP + 0x30 (the player) or + 0x39
 * through ship_text_extended_string (font 16, color 0) on row 1, then
 * message 202 (state 4) or 203 (state 3) on row 3, or message 204 (row 3),
 * message 9 (row 5), the place (font 16, color 128, row 6), message 11
 * (row 7) and the total time (row 8). Columns advance with wrapping. */
void ship_race_result(const ShipRaceResult *, const RosterEntry *setup, const Ship *ships,
                      const Racer *racers, const Racer *viewed, int32_t player, uint8_t laps);

#endif
