/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_reset.h"

void ship_challenge_reset(ChallengeResult *challenge, uint32_t scores[15], uint8_t tallies[31])
{
    for (unsigned i = 0; i < 15; ++i) {
        scores[i] = 0;
        tallies[i] = 0;
        tallies[i + 15] = 0;
        challenge->unknown_02[i] = 0;
        challenge->result = 0;
    }
}
