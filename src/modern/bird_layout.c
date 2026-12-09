/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "ship_abort.h"
/* The first section from start with the route; retail spins forever when the
 * ring has none. */
static Section *bird_route(Section *start, int32_t route)
{
    Section *section = start;
    while (section->route != route) {
        section = section->next;
        if (!section || section == start)
            abort();
    }
    return section;
}
static void bird_setups(ShipBirds *birds, int32_t count, uint8_t disabled, uint8_t mode, uint8_t kind,
                         Section *section)
{
    const int32_t first = birds->count;
    if (first + count > SHIP_BIRD_SETUPS)
        abort();
    for (int32_t i = first; i < first + count; ++i) {
        BirdSetup *setup = &birds->setups[i];
        setup->disabled = disabled;
        setup->count = mode;
        setup->mode = kind;
        setup->section = section;
        setup->selector = (uint8_t)first;
    }
    birds->count = first + count;
}
void ship_bird_layout(ShipBirds *birds, heap_blk *heap, TransformObject *root, Section *start, Section *viewed)
{
    birds->count = 0;
    if (birds->bbird_count > 0) {
        const int32_t route = birds->bbird_count == 16 ? 244 : 195;
        for (int32_t i = 0; i < birds->bbird_count; ++i)
            birds->bbird_models[i] = ship_bird_bbird_model(birds, heap, root, &birds->bbird_frames);
        bird_setups(birds, birds->bbird_count >> 1, 0, 1, 0, bird_route(start, route));
        Section *ahead = viewed;
        for (int i = 0; i < 10; ++i)
            ahead = ahead->next;
        bird_setups(birds, birds->bbird_count >> 1, 0, 3, 1, ahead);
    }
    if (birds->gull_count > 0) {
        const int32_t route = birds->gull_count == 16 ? 76 : 345;
        for (int32_t i = 0; i < birds->gull_count; ++i)
            birds->gull_models[i] = ship_bird_gull_model(birds, heap, root, i, &birds->gull_frames);
        Section *section = bird_route(start, route);
        bird_setups(birds, 4, 1, 1, 0, section);
        section = section->prev;
        bird_setups(birds, 4, 1, 1, 0, section);
        bird_setups(birds, 8, 1, 2, 0, section);
    }
}
