/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effect_simulation.h"

void ship_effect_debris_camera(DebrisRing *ring, int32_t previous[3],
                               const ViewObject *view, int16_t changed)
{
    int32_t x = changed ? 0 : (int32_t)((uint32_t)view->x - (uint32_t)previous[0]);
    int32_t y = changed ? 0 : (int32_t)((uint32_t)view->y - (uint32_t)previous[1]);
    int32_t z = changed ? 0 : (int32_t)((uint32_t)view->z - (uint32_t)previous[2]);
    previous[0] = view->x;
    previous[1] = view->y;
    previous[2] = view->z;
    int32_t brightness = ((int32_t)((uint32_t)x * (uint32_t)x) >> 12) +
                         ((int32_t)((uint32_t)y * (uint32_t)y) >> 12) +
                         ((int32_t)((uint32_t)z * (uint32_t)z) >> 12);
    brightness = (brightness >> 3) + 32;
    if (brightness >= 256)
        brightness = 255;
    for (int32_t i = 0; i < ring->mask; ++i) {
        DebrisRecord *record = &ring->records[i];
        if (!record->lifecycle[0] || record->lifecycle[2] != 1)
            continue;
        record->velocity[0] = x;
        record->velocity[1] = (uint32_t)y + 350u;
        record->velocity[2] = z;
        record->position[1] = (uint32_t)record->position[1] + 350u;
        --record->lifecycle[1];
        record->tail_rgb[0] = brightness;
        record->tail_rgb[1] = brightness;
        record->tail_rgb[2] = brightness;
        if (!record->lifecycle[1])
            record->lifecycle[0] = 0;
    }
}
