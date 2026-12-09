/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

/* Retail wraps subtraction, each product and the sum before signed comparison.
 * This is deliberately not a widened Euclidean-distance calculation. */
static int32_t section_distance(const Section *section, const VECTOR *position)
{
    const int32_t coordinates[3] = {position->vx, position->vy, position->vz};
    uint32_t sum = 0;
    for (unsigned axis = 0; axis < 3; ++axis) {
        uint32_t bits = (uint32_t)coordinates[axis] - (uint32_t)section->pos[axis];
        int32_t delta = bits <= INT32_MAX ? (int32_t)bits
                        : -1 - (int32_t)(UINT32_MAX - bits);
        int32_t scaled = delta >> 4;
        sum += (uint32_t)scaled * (uint32_t)scaled;
    }
    return sum <= INT32_MAX ? (int32_t)sum : -1 - (int32_t)(UINT32_MAX - sum);
}

Section *ship_effect_walk_section(Section *section, VECTOR position, int32_t mode)
{
    unsigned count = mode == 1 ? 20 : 5;
    unsigned back = mode == 1 ? 8 : 2;
    for (unsigned i = 0; i < back; ++i)
        section = section->prev;
    uint8_t flags = section->flags;
    int32_t distance = section_distance(section, &position);
    Section *best = section;
    Section *branch = section->branch;
    for (unsigned i = 0; i < count; ++i) {
        section = section->next;
        if (section->branch != NULL)
            branch = section->branch;
        int32_t current = section_distance(section, &position);
        if (current < distance) {
            distance = current;
            best = section;
        }
    }
    if (branch != NULL) {
        section = !(branch->flags & 8) && (flags & 16) ? branch->next : branch;
        for (unsigned i = 0; i < count; ++i) {
            int32_t current = section_distance(section, &position);
            if (current < distance) {
                distance = current;
                best = section;
            }
            section = branch->flags & 4 ? section->prev : section->next;
        }
    }
    return best;
}
