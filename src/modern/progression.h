#ifndef SHIP_MODERN_PROGRESSION_H
#define SHIP_MODERN_PROGRESSION_H
#include "game/player_profile.h"
#include "roster_entry.h"
#include "challenge_result.h"
#include "code_state.h"
#include <stdbool.h>

void ship_progression_unlock(PlayerProfile *bank,uint8_t all);
/* Resident callers supply modes 0, 1 or 2. Mode 1 indexes eight fixed-width
 * initialized order words; modes 0/2 preserve wrapped 32-bit addition. */
int32_t ship_progression_track(int32_t index,int32_t mode,const int32_t order[8]);
/* 80117bb8: id >=14 is class 0 (id-14), 8..13 class 2 (id-8), 0..7 class 1
 * (id). A negative id returns 0 and leaves *class_out unchanged. */
int32_t ship_challenge_class(int32_t id,int32_t *class_out);
/* 80117c08: class 2 gives index+8 and class 0 index+14 (wrapped); class 1
 * reads challenge_track_map[index] and requires index 0..7 (retail reads a
 * local eight-byte copy); any other class gives 1. */
int32_t ship_challenge_track(int32_t index,int32_t class_id);
/* 801026f0: sets all nine code-entry flags to 1. */
void ship_code_flags_set(CodeState *state);
/* 80117cf4 / 80117d54: challenge_track_order_two[index] and
 * challenge_craft_order[index]. Retail copies the eight words to its stack
 * frame first, so an index outside 0..7 reads other stack words and aborts. */
int32_t ship_challenge_track_order(int32_t index);
int32_t ship_challenge_craft_order(int32_t index);
/* 8012c08c: true when slot CHALLENGE->slot of group CHALLENGE->kind is
 * unlocked in PROFILE->challenge_results[class] (80188a10, class (s8)setup[0x8a])
 * and below 7; then stores slot + 1 to *SLOT (80175eee) and the group to
 * *GROUP (80175ef0). The flag is read before the slot test, as a flat byte
 * of the block; one outside PROFILE aborts. */
bool ship_challenge_next_slot(const PlayerProfile *profile, int8_t class_id, const ChallengeResult *challenge,
                              int16_t *slot, int16_t *group);
/* 801027cc: each of the nine SOURCE characters becomes its first index in
 * challenge_alphabet_e entries 0..37 ('e' and space through 'd'; 0 when
 * absent) in DESTINATION, then STATE (8018ae44) clears edit_indices[0..7] and
 * the entered count and selects DESTINATION[0] after the clear (DESTINATION
 * may lie inside STATE). */
void ship_challenge_encode(CodeState *state, const uint8_t source[9], uint8_t destination[9]);
/* In-race menu course selection globals. */
typedef struct {
    int16_t slot;  /* 80175ee6 */
    int16_t mode;  /* 80175ee8 */
    int16_t craft; /* 80175eea */
    int32_t page;  /* 80175ef4 */
} ShipCourseMenu;
/* 801296fc: sets the page to 8, the mode to speed (s8)setup[8] and the craft
 * to ship_challenge_craft_order(setup[0x81]), and starts at the menu slot of
 * track setup[5] - 1 (classified, mapped through challenge_track_order_one
 * and classified again). From slot ADVANCE on, slot (start + i) % 8 is
 * stored and tested: its track (class (s8)setup[0x8a]) must be unlocked in
 * PROFILE (80188a10) unlocks row MODE; an unlocked course whose craft group
 * flag is set and whose race award is 3 is skipped when ADVANCE is 0 (the
 * ninth such slot returns 0). Returns whether the selection moved (i != 0).
 * Unlock, group and award bytes are read flat in the block, as retail does.
 * Track 0 (retail leaves the class uninitialized), a class 1 slot outside
 * 0..7 (retail reads its stack copy), a craft above 7 or a byte outside
 * PROFILE aborts. */
int32_t ship_next_course(const PlayerProfile *profile, const RosterEntry *setup, int32_t advance, ShipCourseMenu *menu);
#endif
