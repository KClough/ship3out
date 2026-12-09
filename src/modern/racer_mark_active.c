/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_state.h"

void ship_racer_mark_active(Racer *racers, const Ship *ships, uint16_t count, int32_t mode,
                            int32_t force)
{
    for (uint32_t i = 0; i < count; ++i) {
        racers[i].visibility_override = 0;
        if (racers[i].local_view_slot && ((ships[i].flags_ec & 0x8000u) || mode == 2 || force == 1))
            racers[i].visibility_override = 1;
    }
}
