/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "variable_record_ops.h"
#include <string.h>

void ship_winding_swap_colours3(uint8_t *record)
{
    uint8_t first[3];
    memcpy(first, record + 0x10, 3);
    memcpy(record + 0x10, record + 0x18, 3);
    memcpy(record + 0x18, first, 3);
}
