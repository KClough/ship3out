/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_state.h"

bool ship_racer_idle_elapsed(const Racer *primary, const Racer *secondary, uint16_t speed_scale,
                             uint16_t *timer, int32_t limit)
{
    if (primary->held_pad_buttons || (secondary && secondary->held_pad_buttons))
        *timer = 0;
    else
        *timer = (uint16_t)(*timer + speed_scale);
    return limit < (int16_t)*timer;
}
