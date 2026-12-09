/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

void ship_byte_reverse4(uint8_t bytes[4])
{
    const uint8_t b0 = bytes[0], b1 = bytes[1];
    bytes[0] = bytes[3];
    bytes[3] = b0;
    bytes[1] = bytes[2];
    bytes[2] = b1;
}
