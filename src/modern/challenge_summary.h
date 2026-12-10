#ifndef SHIP_MODERN_CHALLENGE_SUMMARY_H
#define SHIP_MODERN_CHALLENGE_SUMMARY_H

#include "challenge_result.h"
#include "menu_text.h"
#include "records_screen.h"
#include "racer.h"

/* Retail 80116fe8: the challenge summary header. MODE 2 draws nothing and
 * returns 30; otherwise it returns 187 after drawing, through 80105b78 in
 * mode 15 (MENU's text renderer, link mode and font override):
 * - "%s CLASS" of SPEED_CLASSES[RESULT->speed_class] (801749b8) at 28,47;
 * - the track name at 28,65: TRACKS (801749f8) read as 32 flat 64-byte
 *   names at (s8)setup[0x8a] * 8 + the menu slot of RESULT->track (class 2:
 *   track + 7, class 1: challenge_track_order_one[track - 1], class 0:
 *   track + 13, reduced to 0..7 as 80117bb8 does);
 * - TEAMS[challenge_craft_order[RESULT->player_ship]] (80175378) at 28,83;
 * - three rows (y 113, 131, 149), each two textured quads (28,y 80x16 and
 *   28,y+12 64x8) from the texture table at (s16)(TEXTURE_BASE + 4) + 2 * row
 *   (TEXTURE_BASE is 801eaa00), then RESULT->kind's targets at x 140: kind 0
 *   places ("%d" plus ST/ND/RD/TH), kind 1 scores ("0%d"), kind 2 times
 *   through 8010f988 (font 16, no fraction, color 128, mode 11), kind 3 the
 *   place, then the time at 252 with one minute digit and the score at 364.
 * Row 2 adds a 56/40/32/112 x 4 underline quad at 140,179 from texture
 * (s16)TEXTURE_BASE + 0/2/1/3 for kinds 0/1/2/3 (kind 3 before its text).
 * Quads come from the text renderer's packet stream (80106350, semi-
 * transparent, blend 1) and are linked after its head in creation order.
 * A speed class above 7, a class outside 0..2, a class-1 track outside 1..8,
 * a flat track name past the 32nd, a ship above 7, an unterminated name or a
 * kind above 3 (retail links an unwritten stack slot) aborts. */
int32_t ship_challenge_summary(const ShipMenuText *menu, ShipExtendedTextRenderer *extended, int32_t mode,
                               const ChallengeResult *result, const RosterEntry *setup, uint16_t texture_base,
                               const char speed_classes[8][8], const char tracks[4][8][64],
                               const char teams[8][64]);

/* Retail 800fe978: the challenge result rows below the summary, whose
 * mode-2 call (80116fe8) only returns 30, so rows start at y 48 and advance
 * 18. Labels are "%s:" or "%s: " of MENU message 0x110 (place), 10 (score),
 * 0x117 (time) or 0x111 (grade) through 8010f3cc (font 16, color 0, SHADE =
 * 80173f9c) at x 28; values are drawn at x 306 in mode 18: PLAYER->place
 * (801a5840) and SCORES[PLAYER->ship_index] & 0xffff7fff (8017c484) through
 * 80110560 (two digits), RESULT->result through 80105558, and the grade
 * through 80105b78. Each target grades 0..2 by the first of RESULT's three
 * targets it meets (place <=, score >=, time <), else 3; kind 3 shows the
 * worst of its three. Grades 0..2 print the medal label 80173950[grade]
 * (GOLD/SILVER/BRONZE) as a format, 3 prints message 0x112. Kind 0 shows
 * place, 1 score, 2 time, 3 all three; other kinds show no rows. Shown NOTES
 * then follow 72 rows lower, each through 8010f3cc at MENU column 0, one row
 * per slot whether or not it is set. A ship index of 15 or more where the
 * score is read, a masked score of six or more digits (ship_text_signed), or
 * a message too long for retail's 256-byte buffer aborts. */
void ship_challenge_report(const ShipMenuText *menu, ShipExtendedTextRenderer *extended, int32_t shade,
                           const ChallengeResult *result, const Racer *player, const uint32_t scores[15],
                           const ShipResultNotes *notes);

#endif
