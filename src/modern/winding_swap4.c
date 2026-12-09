/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "variable_record_ops.h"

void ship_winding_swap4(uint8_t record[4])
{
    const uint8_t first = record[0], third = record[2];
    record[0] = record[1];
    record[1] = first;
    record[2] = record[3];
    record[3] = third;
}
