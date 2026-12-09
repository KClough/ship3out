/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "race_rules.h"

bool ship_pause_blocked(const Racer *racers, const int32_t wrecks[15],
                        const CountdownState *countdown, int32_t mode, int32_t index)
{
    if (countdown->halt == 0) {
        if (index < 0 || index >= 15) abort();
        if (racers[index].destroyed == 0 || wrecks[index] >= 5) return false;
    }
    return mode != 2;
}
