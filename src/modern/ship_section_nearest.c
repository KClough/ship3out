/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "ship_section_internal.h"
void ship_section_nearest(Ship *ship, Gte *gte)
{
    Section *section = ship->section->prev->prev;
    Section *branch = section->branch;
    uint8_t flags = section->flags;
    Section *best = section;
    int32_t distance = ship_section_distance(ship, section, gte);
    for (unsigned i = 0; i < 5; ++i) {
        section = section->next;
        if (section->branch) branch = section->branch;
        int32_t current = ship_section_distance(ship, section, gte);
        if (current < distance) { distance = current; best = section; }
    }
    if (branch) {
        section = branch;
        if (!(branch->flags & 8) && (flags & 16)) section = section->next;
        for (unsigned i = 0; i < 5; ++i) {
            int32_t current = ship_section_distance(ship, section, gte);
            if (current < distance) { distance = current; best = section; }
            section = branch->flags & 4 ? section->prev : section->next;
        }
    }
    ship_section_commit(ship, best, distance);
}
