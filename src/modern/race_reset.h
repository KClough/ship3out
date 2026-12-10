/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACE_RESET_H
#define SHIP_MODERN_RACE_RESET_H

#include "challenge_result.h"
#include <stdint.h>

enum { SHIP_RACE_PROGRESS_BYTES = 0xa8 };

/* 8010271c: clear fifteen score words, tally bytes 0..29, challenge scratch
 * bytes 2..16 and the result halfword in the original interleaved order.
 * Kind/slot, descriptor thresholds and tally byte 30 remain unchanged. */
void ship_challenge_reset(ChallengeResult *, uint32_t scores[15], uint8_t tallies[31]);

/* 80102770: actual scalar backing at 8018ad88. Clear bytes 0..14 and 30..44,
 * then derive byte 0xa7 from byte 0xa5 and the signed track group. All other
 * backing survives. Setup may alias the cleared bytes: selection is read
 * after clearing. Class 1 requires index 0..7; other classes accept any byte
 * and store the low byte of the actual track helper's result. */
void ship_race_progress_reset(uint8_t state[SHIP_RACE_PROGRESS_BYTES], const int8_t *track_group);

#endif
