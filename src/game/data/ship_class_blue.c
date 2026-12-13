/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 4f4ab38bb86f9e17fb01c3fe3663c93f5921222f67699dcaba4f1e2de425ec18
 */
/* The blue component of each ship class's body colour, indexed by
   DAT_801d7038[index].cls. FUN_8014733c builds an RGB colour from the red
   and green bytes at 80176330 and 80176338 plus this one; FUN_80149930
   passes all three to the primitive-colour helper. Eight bytes: one per
   class, the last of the three consecutive tables before the global at
   80176348. */

#include <stdint.h>

/* 80176340 */
const uint8_t ship_class_blue[8] = {0x88, 0x90, 0x18, 0xB0, 0xD0, 0x06, 0xA8, 0x84};
