/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"

int32_t ship_random_next(int32_t *state)
{
    const int32_t value = *state;
    const int32_t next = (value >> 1) ^ (int32_t)((uint32_t)value << 3);
    *state = next;
    return next & 0x7fff;
}
