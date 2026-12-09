/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "variable_record_ops.h"
#include <string.h>

void ship_winding_swap_colours4(uint8_t *record)
{
    uint8_t first[3], second[3];
    memcpy(first, record + 0x14, 3);
    memcpy(second, record + 0x1c, 3);
    memcpy(record + 0x14, record + 0x18, 3);
    memcpy(record + 0x1c, record + 0x20, 3);
    memcpy(record + 0x18, first, 3);
    memcpy(record + 0x20, second, 3);
}
