/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"
#include <stddef.h>
#include "ship_abort.h"
bool ship_challenge_next_slot(const PlayerProfile *profile, int8_t class_id, const ChallengeResult *challenge,
                              int16_t *slot, int16_t *group)
{
    const int32_t next = challenge->slot;
    const int64_t at = (int64_t)offsetof(PlayerProfile, challenge_results) + class_id * 32 + challenge->kind * 8 + next;
    if (at < 0 || at >= (int64_t)sizeof *profile)
        abort();
    if (((const uint8_t *)profile)[at] == 0 || next >= 7)
        return false;
    *slot = (int16_t)(next + 1);
    *group = challenge->kind;
    return true;
}
