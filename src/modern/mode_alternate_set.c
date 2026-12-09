/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

void ship_mode_alternate_set(uint8_t *flag, int32_t mode)
{
    *flag = (uint32_t)mode - 13u < 2u;
}
