/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 7af4cdfe4382f4067710176207c0c553debb8e4e909cbc36d71d4ad107fd63b1
 */
/* The formats FUN_800fe194 prints with sprintf: the round it announces, the
   name it lists, and the pair it prefixes a name with. The image holds them
   in the twenty-eight bytes the three slots take, each string's NUL and the
   padding that follows it. */

#include <stdint.h>

const char format_round_at[16] = "ROUND %d AT %s";
const char format_name[4] = "%s";
const char format_name_pair[8] = "%s: %s";
