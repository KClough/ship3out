#ifndef SHIP_MODERN_RECORDS_SCREEN_H
#define SHIP_MODERN_RECORDS_SCREEN_H

#include "game/player_profile.h"
#include "roster_entry.h"
#include "menu_text.h"

/* Result notes written by 800ff7b8: SHOWN is 80173410; FIRST, SECOND, THIRD
 * and FOURTH are 80173414 / 80173418 / 8017341c / 80173420, each NULL or its
 * text (8018ace0 / 8018ad00 / 8018ad20 / 8018acc0). */
typedef struct {
    uint8_t shown;
    const uint8_t *first, *second, *third, *fourth;
} ShipResultNotes;

/* Retail 80101328: the time-trial records screen. Row 1 is the speed class
 * name (speed (s8)setup[8], SPEED_CLASSES = 801749b8), followed by the medal
 * label (801739b0[MEDAL], 8018ae44 medal_index) and message 278 unless MEDAL
 * is 0 or GAME_MODE (80194b90) is 1. Rows 3..6 are messages 0x106/0x105 and
 * the two PROFILE records (80188a10) of the track setup[5] - 1, split table
 * 1 when GAME_MODE is 1: time through 80105558 in mode 0x12, then the name 48
 * past its end. Shown notes draw from row 9 through 8010f3cc (font 16,
 * colour 0, SHADE = 80173f9c). A speed outside 0..3, a track outside 0..21,
 * a used medal above 3, a record name without a NUL in its nine bytes, or a
 * class line of 64 or more characters (retail's stack buffer) aborts. */
void ship_records_screen(const ShipMenuText *menu, ShipExtendedTextRenderer *extended, int32_t shade,
                         const RosterEntry *setup, int32_t game_mode, uint8_t medal, const char speed_classes[8][8],
                         const PlayerProfile *profile, const ShipResultNotes *notes);

#endif
