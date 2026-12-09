/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_neighbor.h"

int32_t ship_neighbor_forward(const Ship *ships, const ShipListEntry *order,
                              int16_t count, int32_t raw_index)
{
    const int16_t self = (int16_t)(uint16_t)raw_index;
    int32_t position = 0;
    if (count > 0 && order[0].ship_index != self)
        for (position = 1; position < count && order[position].ship_index != self; ++position) {}
    size_t row = (size_t)position;
    for (unsigned examined = 1;; ++examined) {
        position = (int16_t)(uint16_t)((uint32_t)position + 1u);
        ++row;
        if (!(position < count)) {
            row = 0;
            position = 0;
        }
        const int16_t id = order[row].ship_index;
        if (!(ships[id].flags_ec & 0x8000) && id != self)
            return id;
        if (examined >= 15)
            return -1;
    }
}
