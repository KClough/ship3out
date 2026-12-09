/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_effects.h"
bool ship_racers_disabled(const Racer *racers, const int32_t *counters, uint16_t count)
{
    for (uint32_t i = 0; i < count; ++i)
        if (racers[i].control_type == 0 && (racers[i].destroyed == 0 || counters[i] >= 5))
            return false;
    return true;
}
