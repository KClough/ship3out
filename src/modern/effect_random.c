/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

int32_t ship_effect_random(uint32_t *state)
{
    *state = ((int32_t)*state >> 1) ^ (*state << 3);
    return *state & 0x7fff;
}
