/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_neighbor.h"

int32_t ship_neighbor_active(const Ship *ships, const ShipListEntry *order,
                             int16_t count, int32_t self)
{
    return ship_neighbor(ships, order, count, self, 0x18000u);
}
