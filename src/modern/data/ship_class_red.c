/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * d9163fb0745c9cf868594de7edb6d74bbe43a27483b16f08051199128f8a8046
 */
/* The red component of each ship class's body colour, indexed by
   DAT_801d7038[index].cls. FUN_8014733c builds an RGB colour from this byte
   and the green and blue channels at 80176338 and 80176340; FUN_80149930
   passes the same byte to the primitive-colour helper. Eight bytes: one per
   class, the red channel of the three consecutive per-class tables. */

#include <stdint.h>

/* 80176330 */
const uint8_t ship_class_red[8] = {0x30, 0xD0, 0xB8, 0x60, 0x24, 0xCD, 0x68, 0xC0};
