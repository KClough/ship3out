#ifndef SHIP_MODERN_LEAGUE_STANDINGS_H
#define SHIP_MODERN_LEAGUE_STANDINGS_H

#include "game/player_profile.h"
#include "roster_entry.h"
#include "menu_text.h"
#include "racer.h"
#include "ship.h"
#include "standings.h"

/* Retail 800fdf74 over scores 8018ad88; 800fdd48 (scores 8018ad97, the
 * second fifteen) and 800fe758 (scores 8018ad64) are the same routine over
 * other score bytes and have no separate native entries. TABLE is 801888e4,
 * SAVED the 801888a8 copy of the scores the routine leaves behind and NAMES
 * the default pilot names 80173424 (ships DAT_801d7038), indexed only for
 * active ships. The shipped name table has twelve entries, not fifteen.
 *
 * Each ship with unknown_15e set takes the next table slot, filled with the
 * highest unclaimed score among those ships (ties: the BIOS-strcmp smaller
 * name, earliest first), which is then marked claimed (0xfe) until the
 * scores are restored from SAVED. A slot with no unclaimed score keeps its
 * name and repeats the previous pick's index (0 at first) and current
 * score. A name the routine reads must end within its nine bytes: retail
 * would continue into the next record, which shipped names never need, so
 * native aborts. */
void ship_standings_sort(Standing table[15], int32_t saved[15], uint8_t scores[15], const Ship *ships,
                         const char (*names)[9]);

/* Retail 801024c8 is ship_standings_list(menu, table, racers, first, last,
 * 2, 3, 1); 80102384 and 800fe194 inline the same loop from row 3 with
 * columns 0/2. Entries FIRST..LAST-1 of TABLE (801888e4) take one row each
 * from ROW: points through ship_text_signed (width 2) in POINTS_COLUMN and
 * the name in NAME_COLUMN, mode 18 for an entry whose ship is a type-zero
 * racer (8013491c), else 15. Returns the row after the last. An entry
 * outside the table, a ship above 14, an unterminated name or a row past
 * the sixteen DrawState rows aborts: retail would read the following
 * objects, and its callers draw four entries of at most eight. */
int32_t ship_standings_list(const ShipMenuText *, const Standing table[15], const Racer *racers, int32_t first,
                            int32_t last, int32_t row, int32_t points_column, int32_t name_column);
/* 80102384: message 257 on row 1 (column 0, mode 15), then the list. */
void ship_standings_round(const ShipMenuText *, const Standing table[15], const Racer *racers, int32_t first,
                          int32_t last);
/* 800fe194: message 258 on row 1, the list, and when LAST equals the racer
 * count SETUP[0x85] one more row after a gap. ROUND is the next round index
 * LEAGUE[0xa5] + ROUNDS (resource_flags 801749a8, LEAGUE 8018ad88). While
 * ROUND < LEAGUE[0xa6] it shows "ROUND <ROUNDS+2> AT <track>" in mode 15,
 * the track being TRACKS[class][ROUND + 1] (track_names 801749f8, class
 * (s8)SETUP[0x8a]). Otherwise it shows message 307 when the first two
 * entries tie, else message 264 ": " the leader's name, in mode 18; then the
 * first type-zero entry within the count may replace the best result
 * PROFILE->best[class][(s8)SETUP[8]] (80188a10): with the full (ROUNDS + 1)
 * * 10 points only for a different points byte or a lower ship unknown_10c
 * time (stored), otherwise for more points; a replacement copies the
 * LEAGUE[0x2d + ship * 8 + round] points of rounds 0..ROUNDS, the points
 * byte and the name. Each type-zero entry among the leaders tied on points
 * with (s8)SETUP[8] < 3 sets PROFILE byte 0x2168 + ((s8)SETUP[8] + 1) * 9 +
 * class * 36, which for classes 2/3 lands in the best results.
 * Aborts where retail leaves its objects: a class outside 0..3 or a track
 * past the class's eight, a SETUP[8] outside 0..3 for the best result, more
 * than eight rounds, a name longer than eight, text of 40 bytes or more
 * (the stack buffer) or a flag byte outside PROFILE; and as the list. */
void ship_standings_championship(const ShipMenuText *, const Standing table[15], const Racer *racers,
                                 const Ship *ships, const RosterEntry *setup, const uint8_t *league, uint8_t rounds,
                                 const char tracks[4][8][64], PlayerProfile *profile, int32_t first, int32_t last);

#endif
