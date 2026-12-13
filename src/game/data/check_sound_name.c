/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * f7a96bd2aeeecd6ce30ad61d046d55fb7d858a0273cc7fe800aef7397f788452
 */
/* The name of the checkpoint sound: FUN_80106518 passes it to FUN_80105b78 with
   the two sample tables when it plays the checkpoint cue. The image keeps it
   in the eight bytes the slot has, the string's NUL and the padding that
   follows it, and the four bytes after that are the gap the next table's
   alignment leaves. */

#include <stdint.h>

const char check_sound_name[8] = "CHECK";
const uint8_t check_sound_name_gap[4] = { 0 };
