/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 8b4369707d76131b7adb92ea48c3008dd66f10534bc03ea723d13f0ae06a196d
 */
/* The cheat activation messages FUN_80100094 prints through cheat_msg_alltrack and friends
   when each of the first twelve cheat codes is entered, an END marker, two printf
   formats, and the split/full-screen display mode strings a table at 80173c40 points
   to. All twenty-eight objects sit in one 568-byte block because they happen to be
   contiguous in the image: a maximal gap no function or other unit accounts for.
   FUN_80100094 reads the twelve cheat messages; nothing in the image has been found
   that reads the END marker, the two formats, or the display strings directly. */

#include <stdint.h>

/* 8016d148: message printed when ALLTRACK is activated */
const char cheat_msg_alltrack[16] = "cheat circuits\n";
/* 8016d158: message printed when PROTO is activated */
const char cheat_msg_proto[16] = "cheat bonus\n";
/* 8016d168: message printed when PHANTOM is activated */
const char cheat_msg_phantom[16] = "cheat phantom\n";
/* 8016d178: message printed when ALLTNT is activated */
const char cheat_msg_alltnt[20] = "cheat tournaments\n";
/* 8016d18c: message printed when ALLCNG is activated */
const char cheat_msg_allcng[20] = "cheat challenges\n";
/* 8016d1a0: message printed when NOFEAR is activated */
const char cheat_msg_nofear[24] = "cheat invunerability\n";
/* 8016d1b8: message printed when NOPAIN is activated */
const char cheat_msg_nopain[20] = "cheat hyperthrust\n";
/* 8016d1cc: message printed when UNLIMIT is activated */
const char cheat_msg_unlimit[16] = "cheat weapons\n";
/* 8016d1dc: message printed when COLLIDE is activated */
const char cheat_msg_collide[20] = "cheat collision\n";
/* 8016d1f0: message printed when MIRROR is activated */
const char cheat_msg_mirror[16] = "cheat teams\n";
/* 8016d200: message printed when CRAFTS is activated */
const char cheat_msg_crafts[24] = "cheat white speed-ups\n";
/* 8016d218: message printed when AXCEL is activated */
const char cheat_msg_axcel[16] = "cheat ships\n";
/* 8016d228: end marker after the cheat messages */
const char end_marker[4] = "END";
/* 8016d22c: printf format, no code found that reads it */
const char format_triple[12] = "%s %s %s";
/* 8016d238: printf format, no code found that reads it */
const char format_double[8] = "%s %s";
/* 8016d240: display mode string, table at 80173c40 points here */
const char display_split_vertical_wide_average[28] = "SPLIT VERTICAL WIDE AVERAGE";
/* 8016d25c: display mode string, table at 80173c40 points here */
const char display_split_vertical_wide_height[28] = "SPLIT VERTICAL WIDE HEIGHT";
/* 8016d278: display mode string, table at 80173c40 points here */
const char display_split_vertical_wide_width[28] = "SPLIT VERTICAL WIDE WIDTH";
/* 8016d294: display mode string, table at 80173c40 points here */
const char display_split_vertical_average[24] = "SPLIT VERTICAL AVERAGE";
/* 8016d2ac: display mode string, table at 80173c40 points here */
const char display_split_vertical_height[24] = "SPLIT VERTICAL HEIGHT";
/* 8016d2c4: display mode string, table at 80173c40 points here */
const char display_split_vertical_width[24] = "SPLIT VERTICAL WIDTH";
/* 8016d2dc: display mode string, table at 80173c40 points here */
const char display_split_horizontal_average[28] = "SPLIT HORIZONTAL AVERAGE";
/* 8016d2f8: display mode string, table at 80173c40 points here */
const char display_split_horizontal_height[24] = "SPLIT HORIZONTAL HEIGHT";
/* 8016d310: display mode string, table at 80173c40 points here */
const char display_split_horizontal_width[24] = "SPLIT HORIZONTAL WIDTH";
/* 8016d328: display mode string, table at 80173c40 points here */
const char display_full_wide_average[28] = "FULL SCREEN WIDE AVERAGE";
/* 8016d344: display mode string, table at 80173c40 points here */
const char display_full_wide_height[24] = "FULL SCREEN WIDE HEIGHT";
/* 8016d35c: display mode string, table at 80173c40 points here */
const char display_full_wide_width[24] = "FULL SCREEN WIDE WIDTH";
/* 8016d374: display mode string, table at 80173c40 points here */
const char display_full_screen[12] = "FULL SCREEN";
