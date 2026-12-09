/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 2fcb2272c1a6e1ebdf45571fca578fbe33f6368542431339951943b40be06c1c
 */
/* 801762e0, 32 bytes: triangle subdivision levels indexed by the render
 * selector and flag bits 4–5. Retail FUN_80170d3c copies them to scratchpad.
 *
 * The bytes are eight zeros, four ones and four twos, then sixteen bytes
 * mixing 0, 1 and 2. FUN_80170d3c forms this address with a lui/ori pair
 * and copies the block as eight words to 0x1f800078, beside the 36-byte
 * block at 80176300 that it copies to 0x1f800098. It runs at the end of
 * FUN_801422fc's view-camera section walk, before FUN_80170e04 consumes
 * the per-section words.
 *
 * The triangle renderer uses each level to pick a row of the adjacent
 * vertex index table at 80176300.
 */
#include <stdint.h>

/* 801762e0 */
const uint8_t triangle_subdivision_levels[32] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    1, 1, 1, 1, 2, 2, 2, 2,
    1, 1, 2, 1, 2, 1, 1, 1,
    0, 0, 1, 0, 1, 0, 0, 0,
};
