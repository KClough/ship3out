/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 2143dd4edf01a136ac8283f045f8b62931df284a9429328a8c46953f2d0b25b3
 */
/* 80176300, 36 bytes: triangle vertex indices grouped by subdivision level,
 * copied to scratchpad beside the level lookup at 801762e0.
 *
 * The view-section tail at 8017152c (inside FUN_80170e04's mapped range)
 * forms this address with a lui/ori pair and copies nine words from
 * 80176300 to 1f800098, immediately after copying 801762e0..801762ff as
 * eight words to 1f800078. It then initializes the clip input at 801e25d0
 * with mode 2, depth bias 20 and a three-vertex count.
 *
 * Each level has a 12-byte row. The renderer consumes 1, 2 or 4 triples
 * from that row to select vertices for the emitted triangles.
 */
#include <stdint.h>

/* 80176300 */
const uint8_t triangle_subdivision_vertex_indices[36] = {
    0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x02, 0x03,
    0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x04, 0x02, 0x04, 0x03, 0x02, 0x03, 0x05,
    0x02, 0x05, 0x01, 0x02,
};
