/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_selection.h"

int32_t ship_racer_primary(uint8_t mode, int16_t flag)
{
    if (mode == 2 || flag == 0)
        return 9;
    return mode != 0 ? 8 : 9;
}
