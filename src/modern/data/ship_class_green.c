/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 46ac122e111d2c03f3e9f2b711aaf5688c1aa354c28d3a0779b412f99234bcbd
 */
/* The green component of each ship class's body colour, indexed by
   DAT_801d7038[index].cls. FUN_8014733c builds an RGB colour from the red
   byte at 80176330, this byte and the blue at 80176340; FUN_80149930 passes
   it to the primitive-colour helper. Eight bytes: one per class. */

#include <stdint.h>

/* 80176338 */
const uint8_t ship_class_green[8] = {0xA0, 0x08, 0x30, 0x70, 0x58, 0x73, 0x58, 0x90};
