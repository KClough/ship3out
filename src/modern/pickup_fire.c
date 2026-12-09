/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "pickup_install.h"

void ship_pickup_fire(Ship *ship, int32_t index, uint8_t pickup, const ShipPickupInstall *in)
{
    if (pickup == 13) {
        ship_pickup_install(ship, index, 14, in);
        ship_pickup_install(ship, index, 15, in);
    } else {
        ship_pickup_install(ship, index, pickup, in);
    }
}
