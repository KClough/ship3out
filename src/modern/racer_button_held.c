/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_state.h"

bool ship_racer_button_held(int32_t buttons, const Racer *racer)
{
    if (!racer)
        return false;
    const unsigned shift = racer->local_view_slot != 1 ? 4 : 0;
    return (buttons & (2 << shift)) != 0;
}
