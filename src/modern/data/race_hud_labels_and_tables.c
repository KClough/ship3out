/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * ba711cf0ef15ebfa58cfaac205c631dcd992f509032ceda66b86824cfc4a8066
 */
/* The race HUD's text and indicator tables. FUN_80107e18 sprintf's the lap
   format with the ship's lap count and the current lap time; FUN_801091f8
   divides the speed by one of the four thrust divisors, indexed by the
   recorded control byte; FUN_8010abfc copies the 21-entry icon cycle and
   indexes it by the ship's icon state, and prints the PIT label through
   FUN_80105b78; FUN_8010b8d0 copies the 15-entry arrow table and uses the
   entry for the gap to the nearest rival as the direction indicator; and
   FUN_8010d1b0 draws the [Demo] tag with FUN_8010f3cc and brackets the
   replay or attract value with "[" and "]", or prints "[R]".

   The range is the gap between two matched functions' rodata: it starts
   where FUN_801078d4's 52-byte rodata ends (8016d478) and stops where
   FUN_8010e078's 24-byte rodata begins (8016d530). The two 2-byte zero
   gaps after the int16_t tables and the 4-byte one at the end are the
   alignment the next object needs, which is why each string slot is
   padded to four bytes rather than ending at its NUL. The gaps after
   the two int16_t tables are the compiler's `.align 2` before the next
   object, so they are not declared. */

#include <stdint.h>

const char lap_time_format[12] = "LAP %d:%d";

/* 125, 167, 209 and 250, one per control byte the thrust bar reads. */
const int32_t thrust_divisors[4] = {125, 167, 209, 250};

/* Three 0..3 ramps the icon state walks up and down. */
const int16_t hud_icon_cycle[21] = {
    0, 1, 2, 3, 2, 1, 0, 0, 1, 2, 3, 2, 1, 0, 0, 1, 2, 3, 2, 1, 0,
};

const char pit_label[4] = "PIT";

/* A symmetric ramp, 3 down to 0 and back up, one entry per direction. */
const int16_t arrow_table[15] = {
    3, 2, 1, 0, 0, 1, 2, 3, 2, 1, 0, 0, 1, 2, 3,
};

const char demo_tag[8] = "[Demo]";
const char replay_tag[4] = "[R]";
const char bracket_open[4] = "[";
const char bracket_close[4] = "]";

/* The alignment slack before FUN_8010e078's rodata at 8016d530. */
const uint8_t race_hud_gap[4] = { 0 };
