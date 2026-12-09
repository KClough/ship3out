/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

void ship_byte_swap16(uint8_t bytes[2])
{
    const uint8_t first = bytes[0];
    bytes[0] = bytes[1];
    bytes[1] = first;
}
