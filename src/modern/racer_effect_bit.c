/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_effects.h"
bool ship_racer_effect_bit(const Racer *racers, int32_t index, uint32_t word)
{
    if (index == -1) return false;
    unsigned shift = racers[index].local_view_slot == 1 ? 0 : 4;
    return (word & (1u << shift)) != 0;
}
