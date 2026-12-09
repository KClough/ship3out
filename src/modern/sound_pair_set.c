/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

void ship_sound_pair_set(uint8_t pairs[16], int32_t slot, int32_t on, int32_t level)
{
    uint8_t *pair = &pairs[(slot & 7) * 2];
    pair[0] = (uint8_t)on;
    pair[1] = (uint8_t)level;
}
