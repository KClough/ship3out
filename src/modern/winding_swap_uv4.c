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

void ship_winding_swap_uv4(uint8_t *record)
{
    if (record[0] != 4 && record[0] != 8)
        return;
    swap_pair(record + 8, record + 10);
    swap_pair(record + 12, record + 14);
}
