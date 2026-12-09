/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_selection.h"

int32_t ship_racer_secondary(int32_t gate, int16_t flag, uint8_t mode)
{
    if (gate == 0)
        return -1;
    if (flag == 0)
        return 10;
    return mode == 0 ? 10 : 11;
}
