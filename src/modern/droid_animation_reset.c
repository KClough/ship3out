/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "rescue_droid.h"

void ship_droid_animation_reset(EventScript *script)
{
    for (unsigned channel = 0; channel < 6; ++channel) {
        if (script->active[channel] == 0) continue;
        script->pos[channel] = 0;
        script->last[channel] = 0;
        script->counter[channel] = 0;
    }
}
