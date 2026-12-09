/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

bool ship_menu_value_set(uint32_t *state, uint32_t value)
{
    *state = value;
    return value <= 0x7a11fu;
}
