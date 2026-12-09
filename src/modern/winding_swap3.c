/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "variable_record_ops.h"

void ship_winding_swap3(uint8_t record[3])
{
    const uint8_t first = record[0];
    record[0] = record[2];
    record[2] = first;
}
