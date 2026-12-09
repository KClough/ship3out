/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"
#include "ship_abort.h"

void ship_lock_on_targets(ShipLockOn locks[15], const Ship ships[15], uint8_t player,
                          const ViewCamera *camera, int32_t aspect, Gte *gte, ShipLockOnOverlay (*overlays)[2])
{
    if (player >= 15)
        abort(); /* past the fifteen ships and lock-on states */
    const Ship *ship = &ships[player];
    if (ship->pickup != 7 || !(ship->flags & 0x40))
        return;
    for (int32_t index = 0; index < 15; ++index)
        for (int32_t slot = 0; slot < 2; ++slot)
            if (ship->target[slot] == index)
                ship_lock_on_project(&locks[player], slot, &ships[index], camera, aspect, gte,
                                     overlays ? &overlays[player][slot] : NULL);
}
