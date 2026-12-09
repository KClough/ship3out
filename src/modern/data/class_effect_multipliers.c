/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 4be77b80ae3ceca1edbcf583c20235865efae4f6cdd420d2f5c66d7cf43bdc06
 */
/* 801761f8, 36 bytes: the eight per-class signed multipliers FUN_801562b8
 * applies to its effect amount, plus the trailing zero word.
 *
 * The values are 48, 64, 80, 64, 80, 80, 48 and 80 in 1/64 units, so a
 * class scales the amount by 0.75, 1.0 or 1.25. FUN_801562b8 reads
 * class_effect_multipliers[ship.cls] for every effect except ids 0x80 and 0x83,
 * multiplies the amount by that entry and shifts right by 6.
 *
 * The ninth word at 80176218 is initialized zero and no reconstructed
 * reader forms its address; the speed-increment table ends just before
 * this one and the live halfword begins at 8017621c. No padding.
 */
#include <stdint.h>

/* 801761f8 */
const int32_t class_effect_multipliers[8] = {48, 64, 80, 64, 80, 80, 48, 80};

/* 80176218 */
const int32_t DAT_80176218 = 0;
