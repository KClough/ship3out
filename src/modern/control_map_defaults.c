/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "control_map.h"
#include <string.h>
void ship_control_map_defaults(ShipControlMap *map)
{
    static const uint16_t rows[8][3] = {
        {0x1000, 0x0000, 0x1000}, {0x2000, 0x8ff0, 0x2000}, {0x8000, 0x1000, 0x8000},
        {0x0200, 0x0800, 0x0200}, {0x0100, 0x8ff2, 0x0100}, {0x4000, 0x8ff1, 0x4000},
        {0x0800, 0x2000, 0x0800}, {0x0400, 0x0000, 0x0400},
    };
    for (unsigned action = 0; action < 8; ++action)
        for (unsigned player = 0; player < 2; ++player)
            memcpy(map->action[action][player], rows[action], sizeof rows[action]);
}
