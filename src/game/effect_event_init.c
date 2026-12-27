/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
#include "heap.h"

#include <string.h>

ShipEventStorage *ship_effect_event_init(heap_blk *heap)
{
    ShipEventStorage *storage = ship_heap_alloc_rear(heap, sizeof *storage);
    storage->index = 0;
    storage->mask = 255;
    memset(storage->lifetimes, 0, sizeof storage->lifetimes);
    memset(storage->live, 0, sizeof storage->live);
    /* Retail clears 255 active bytes, although insertion wraps over 256. */
    for (unsigned i = 0; i < 255; ++i)
        storage->records[i].active = 0;
    for (unsigned i = 256; i < SHIP_EVENT_CAPACITY; ++i)
        storage->records[i].active = 0;
    return storage;
}

void ship_effect_event_widen(ShipEventStorage *storage, bool wide)
{
    const uint32_t mask = wide ? SHIP_EVENT_CAPACITY - 1u : 255u;
    if (storage->mask == mask)
        return;
    for (uint32_t i = 255; i < (wide ? 256u : SHIP_EVENT_CAPACITY); ++i)
        storage->records[i].active = 0;
    storage->index &= mask;
    storage->mask = mask;
    ship_effect_event_reindex(storage);
}
