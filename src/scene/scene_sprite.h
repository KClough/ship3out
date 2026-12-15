#ifndef SHIP_SCENE_SPRITE_H
#define SHIP_SCENE_SPRITE_H

#include "wipe/scene.h"

/* Full stores the emitter's dimensions, not the dimensions of a possibly
 * unrelated point after 16-bit narrowing. Both views still build the same
 * integer pixel footprint. Only Classic has an exact hardware IR0. */
static inline void scene_sprite_offsets(int32_t out[4][2], const SceneSpriteScale *scale,
                                        int32_t depth, unsigned screen, int cue)
{
    int32_t size = scale->size;
    if (scale->mode == SCENE_SIZE_SMOKE) {
        if (cue < 0) {
            int64_t q = (((int64_t)screen << 16) + depth / 2) / depth;
            if (q > 0x1ffff) q = 0x1ffff;
            cue = (int32_t)((scale->dqb + scale->dqa * q) >> 12);
            if (cue < 0) cue = 0;
        }
        size = size * (cue > 3072 ? 1024 : 4096 - cue) >> 12;
    } else if (scale->mode == SCENE_SIZE_GROW) {
        if (depth < 2048) {
            size = (int32_t)((int64_t)size * depth >> 11);
            if (size < 12) size = 12;
        }
    } else if (scale->mode == SCENE_SIZE_PERSPECTIVE) {
        size = (int32_t)(scale->size << 10) / depth;
    } else {
        size = depth >= 16384 ? 8 : size - (int32_t)((int64_t)size * depth >> 14);
        if (size < 8) size = 8;
    }
    if (scale->mode == SCENE_SIZE_ROTATED || scale->mode == SCENE_SIZE_PERSPECTIVE) {
        for (unsigned a = 0; a < 2; ++a) {
            const int32_t x = (int32_t)((uint32_t)scale->axis[0][a] * (uint32_t)size) >> 12;
            const int32_t y = (int32_t)((uint32_t)scale->axis[1][a] * (uint32_t)size) >> 12;
            out[0][a] = -y;
            out[1][a] = x;
            out[2][a] = -x;
            out[3][a] = y;
        }
    } else {
        const int32_t lo = -(size >> 1), hi = size + lo;
        for (unsigned k = 0; k < 4; ++k) {
            out[k][0] = k & 1 ? hi : lo;
            out[k][1] = k & 2 ? hi : lo;
        }
    }
}

#endif
