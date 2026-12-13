/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 2cc3a94e539e3654c565c8fee20656209a1e819f8e202da40c0b3201e7f66e25
 */
/* 801783e0, 12 bytes: speed-indexed byte increments and zero tail.
 *
 * FUN_801508cc reads one byte to advance its per-frame distance
 * accumulator: gear bytes 0..7 are 7, 8, 9, 10, 12, 13, 14 and 15, and
 * the boost flag DAT_801973a4 adds 4 to the index, selecting the upper
 * group. The four zero bytes at 801783e8 keep the addressed range inside
 * this unit; they are not instructions or linker alignment, and the
 * independent profile table begins at 801783ec.
 */
#include <stdint.h>

/* 801783e0 */
const uint8_t speed_increments[12] = {7, 8, 9, 10, 12, 13, 14, 15, 0, 0, 0, 0};
