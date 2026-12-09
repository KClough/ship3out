/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "ship_abort.h"
TrackObject *ship_circuit_nearest_object(const ShipCircuitResources *resources,
    const s32 position[3], const Section *section)
{
    if (!section->objects) abort();
    u16 first_index = section->objects[0];
    if (first_index >= resources->object_count) abort();
    s32 best_distance = INT32_MAX;
    /* Retail reads the first backing index before checking the signed count;
     * callers must provide that readable index even for a nonpositive count. */
    TrackObject *best = resources->objects[first_index];
    for (s32 i = 0; i < section->object_count; ++i) {
        u16 index = section->objects[i];
        if (index >= resources->object_count) abort();
        TrackObject *object = resources->objects[index];
        s32 x = (s32)((u32)position[0] - (u32)object->x);
        s32 y = (s32)((u32)position[1] - (u32)object->y) >> 2;
        s32 z = (s32)((u32)position[2] - (u32)object->z);
        /* Retail NEGU and low-word products wrap, including INT32_MIN's
         * negative magnitude and large vertically separated objects. */
        s32 abs_x = (s32)(x < 0 ? 0u - (u32)x : (u32)x);
        s32 abs_z = (s32)(z < 0 ? 0u - (u32)z : (u32)z);
        if (abs_x < 20000 && abs_z < 20000) {
            s32 distance = (s32)((u32)x * (u32)x + (u32)y * (u32)y + (u32)z * (u32)z);
            if (distance < best_distance) { best_distance = distance; best = object; }
        }
    }
    return best;
}
