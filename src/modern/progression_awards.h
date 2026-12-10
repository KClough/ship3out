/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_PROGRESSION_AWARDS_H
#define SHIP_MODERN_PROGRESSION_AWARDS_H
#include "records_screen.h"
#include "code_state.h"
#include "ship.h"
#include "racer.h"
#include "challenge_result.h"
#include <stdint.h>

typedef struct {
    PlayerProfile *profile;  /* real 80188a10 owner, including note text aliases */
    CodeState *entry;
    ShipResultNotes *notes;
    const uint8_t *const *messages; /* real 347-entry 8017bf1c text table */
    const uint8_t *class_ranges;    /* nine shared bytes at 80175ca0 */
    uint8_t *special_reward;       /* live 80175ebc byte */
    const uint8_t *class_rewards;  /* two reached bytes at 80175eec */
    int32_t mode;
} ShipProgressionAwards;
/* 801018f0: actual championship/challenge/race award propagation and notes.
 * All fixed-address award/unlock aliases resolve inside PROFILE. Note storage
 * at profile offsets 0x22b0/0x22d0/0x22f0/0x2310 is the actual shared backing,
 * not four independent buffers; notes point directly into it. Reached strings
 * must terminate within their actual owners and writes remain inside PROFILE.
 * Class ranges must describe terminating byte loops (no upper endpoint 255).
 * Uses real native track/craft permutation helpers; no callback substitutes. */
void ship_progression_awards(const ShipProgressionAwards *);

typedef struct {
    const ShipProgressionAwards *progression;
    const Ship *ships;
    const Racer *racers, *selected;
    const uint32_t *scores;
    const RosterEntry *setup;
    const ChallengeResult *challenge;
    int32_t split;
} ShipRaceAwards;
/* 800ff7b8: grade the finished racer, clear/publish actual shared result notes
 * and run native award propagation. Index and reached selected ship are 0..14.
 * Profile indices retain retail flat-byte aliases; reached bytes must be backed.
 * Unknown challenge kinds use placement, but their awarded slot-7 message reads
 * unwritten register residue in retail and is outside the native contract. */
void ship_race_awards(const ShipRaceAwards *, int32_t index);
#endif
