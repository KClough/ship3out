/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 6921c887d56908f0681e3ccd39a3ae64ebb20182b4f4c39f873d8d2cb8466e7d
 */
/* 80173950, 224 bytes: the challenge-result medal labels, two arrays of
 * 32-byte slots.
 *
 * FUN_800fe978 formats the earned medal on the challenge result page by
 * sprintf with the label's own address: DAT_80173950 (GOLD) when the place
 * or score beats the first limit in the ChallengeSettings record,
 * DAT_80173970 (SILVER) the second and DAT_80173990 (BRONZE) the third.
 * FUN_80100f10 and FUN_80101328 index DAT_801739b0 by the recorded medal
 * rank unknown_32, 0..3: NO MEDAL, BRONZE, SILVER, GOLD.
 *
 * Both arrays are char[32] records, NUL-padded: 224 bytes, ending at the
 * challenge character-table descriptor 80173a30 without padding.
 */
#include <stdint.h>

/* 80173950: the gold, silver and bronze labels FUN_800fe978 sprintfs */
const char challenge_podium_medal_labels[3][32] = {
    "GOLD",
    "SILVER",
    "BRONZE",
};

/* Retail DAT_801739b0: the labels FUN_80100f10 and FUN_80101328 pick by medal rank. */
const char medal_labels[4][32] = {
    "NO MEDAL",
    "BRONZE",
    "SILVER",
    "GOLD",
};
