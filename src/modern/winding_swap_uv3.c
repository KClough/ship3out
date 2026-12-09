/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "variable_record_ops.h"

static void swap_pair(uint8_t *a, uint8_t *b)
{
    const uint8_t a0 = a[0], a1 = a[1];
    a[0] = b[0];
    a[1] = b[1];
    b[0] = a0;
    b[1] = a1;
}

void ship_winding_swap_uv3(uint8_t *record)
{
    if (record[0] == 2)
        swap_pair(record + 8, record + 12);
    else if (record[0] == 6)
        swap_pair(record + 4, record + 8);
}
