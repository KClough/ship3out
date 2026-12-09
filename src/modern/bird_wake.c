/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "ship_abort.h"
/* Whether `target` is among the six sections from `start` forward or the
 * five from `start` back. */
static bool bird_near(const Section *start, const Section *target)
{
    const Section *s = start;
    for (unsigned i = 0; i < 6; ++i, s = s->next)
        if (s == target)
            return true;
    s = start;
    for (unsigned i = 0; i < 5; ++i, s = s->prev)
        if (s == target)
            return true;
    return false;
}
void ship_bird_wake(ShipBirds *birds, const Section *section)
{
    if (birds->bbird_count <= 0 && birds->gull_count <= 0)
        return;
    for (int32_t i = 0; i < birds->count; ++i) {
        const BirdEntry *bird = &birds->entries[i];
        if (bird->species >= 2 || bird->group_id != -1 || bird->placement_mode != 1 || bird->shown == 0) {
            continue;
        }
        const Section *start = section->prev;
        if (!bird->state)
            abort();
        const uint8_t mode = ((const ShipBirdRecord *)bird->state)->mode;
        const bool near = mode != 5 && bird_near(start, bird->section);
        if (!near)
            continue;
        if (mode == 4) {
            ship_bird_signal(birds, bird->bird_id, 0, 5);
            ship_bird_signal(birds, birds->entries[i].bird_id, 1, 31);
        } else {
            ship_bird_signal(birds, bird->bird_id, 0, bird->species == 0 ? 0 : 1);
        }
    }
}
