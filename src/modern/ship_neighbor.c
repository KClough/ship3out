/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_neighbor.h"

int32_t ship_neighbor(const Ship *ships, const ShipListEntry *order,
                       int16_t count, int32_t raw_index, uint32_t excluded)
{
    int16_t self = (int16_t)(uint16_t)raw_index;
    int16_t i = 0;
    while (i < count && order[i].ship_index != self)
        ++i;
    for (unsigned n = 0; n < 15; ++n) {
        if (i == 0)
            i = count;
        i = (int16_t)(uint16_t)((uint16_t)i - 1u);
        int16_t id = order[i].ship_index;
        if (!(ships[id].flags_ec & excluded) && id != self)
            return id;
    }
    return -1;
}
