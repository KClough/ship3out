/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * b2acd04a799d144339b1b1052c5784ed79dd67886b1baf5a2dd919bf5529e8bd
 */
/* 80174800, 48 bytes: the two-character pickup labels.
 *
 * Sixteen three-byte slots, one per Ship.pickup value: two ASCII letters and
 * a NUL. FUN_801078d4 indexes the table as pickup_labels[pickup * 3] and hands
 * the slot to FUN_80105b78, which draws it at the pickup column of the HUD.
 * Its switch on pickup - 1 covers the fourteen named types; slots 14 and 15
 * are the six trailing zero bytes and are never named but stay live table
 * entries.
 *
 * The labels in index order are NW, AP, CL, ED, FW, GS, MI, MM, PB, FT, QD,
 * RF, EP and RK. They are data, not code addresses: the range ends at the
 * live word cluster 80174830 with no padding. One array rather than sixteen
 * char[3] objects, because gcc word-aligns arrays and would insert a pad
 * byte between the slots.
 */
#include <stdint.h>

/* 80174800 */
const char pickup_labels[48] =
    "NW\0AP\0CL\0ED\0FW\0GS\0MI\0MM\0PB\0FT\0QD\0RF\0EP\0RK\0";
