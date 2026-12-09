/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

void ship_words6_set(uint32_t destination[6], uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3,
                     uint32_t w4, uint32_t w5)
{
    destination[0] = w0;
    destination[1] = w1;
    destination[2] = w2;
    destination[3] = w3;
    destination[4] = w4;
    destination[5] = w5;
}
