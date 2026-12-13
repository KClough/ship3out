/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 75708cbe57ca8ad6c0d210b3c3a06f6264b41df73e433513ccfe04c1d9705f21
 */
/* 80175cc4, 16 bytes: initial challenge/mission time limits.
 *
 * Four uint16_t[2] records hold the starting countdown for setup classes
 * 0..3: 2000, 2000, 1000 and 1000, each followed by zero.
 * FUN_80119a50 copies the selected record's first halfword into every
 * racer's unknown_344 countdown timer, then adds the applicable bonus
 * hundreds. FUN_8010d808 decrements that timer, and FUN_8010e71c and
 * FUN_80106518 read it for the time display and bonus checks.
 *
 * The second halfword of each record is initialized zero and has no
 * recorded reader. The range ends at the next live global 80175cd4.
 */
#include <stdint.h>

/* 80175cc4 */
const uint16_t challenge_time_limits[4][2] = {
    {2000, 0},
    {2000, 0},
    {1000, 0},
    {1000, 0},
};
