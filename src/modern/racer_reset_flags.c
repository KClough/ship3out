/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_effects.h"
void ship_racer_reset_flags(Racer *racers, int32_t selected)
{
    Racer *racer = &racers[selected];
    for (unsigned i = 0; i < 7; ++i) {
        racer->wingtip_trail_0->entries[i].flag = 0;
        racer->wingtip_trail_1->entries[i].flag = 0;
    }
}
