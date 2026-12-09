/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_effects.h"
bool ship_racer_type_zero_mode_zero(const Racer *racers, int32_t index)
{
    return index >= 0 && racers[index].control_type == 0 && racers[index].participant_enabled == 0;
}
