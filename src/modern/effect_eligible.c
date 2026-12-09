/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"
bool ship_effect_eligible(const Racer *racer, uint32_t word, uint32_t state)
{
    uint32_t own = racer->local_view_slot == 1 ? 2u : 1u;
    uint32_t other = racer->local_view_slot == 1 ? 1u : 2u;
    return (word & ~own) == (state | other);
}
