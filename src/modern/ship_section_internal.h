/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_SHIP_SECTION_INTERNAL_H
#define SHIP_MODERN_SHIP_SECTION_INTERNAL_H
#include "ship.h"
#include "wipe/gte.h"
#include <stdint.h>
static inline int32_t ship_section_distance(const Ship *ship,
                                            const Section *section, Gte *gte)
{
    gte_write_data(gte, 9, (uint32_t)ship->pos.vx - (uint32_t)section->pos[0]);
    gte_write_data(gte, 10, (int32_t)((uint32_t)ship->pos.vy - (uint32_t)section->pos[1]) >> 2);
    gte_write_data(gte, 11, (uint32_t)ship->pos.vz - (uint32_t)section->pos[2]);
    gte_execute(gte, 0x4a000028);
    return (int32_t)(gte_read_data(gte, 25) + gte_read_data(gte, 26) + gte_read_data(gte, 27));
}
static inline void ship_section_commit(Ship *ship, Section *section, int32_t distance)
{
    if (distance > 0x2ebae4 && (section->flags & 2)) ship->flags_ec |= 0x2000;
    else ship->flags_ec &= ~0x2000u;
    if (distance > 0xd0e490) ship->flags |= 0x10;
    else ship->flags &= ~0x10u;
    ship->section = section;
}
/* Returns the slot taken, 4 for none. */
static inline unsigned ship_section_insert(Section **candidates, int32_t *distances,
                                           Section *section, int32_t distance)
{
    for (unsigned j = 0; j < 4; ++j) {
        if (distances[j] < distance) continue;
        for (unsigned k = 3; k > j; --k) {
            distances[k] = distances[k - 1];
            candidates[k] = candidates[k - 1];
        }
        distances[j] = distance; candidates[j] = section;
        return j;
    }
    return 4;
}
#endif
