#ifndef WIPE_R_CULL_H
#define WIPE_R_CULL_H

#include <SDL3/SDL.h>

/* The vertex shaders emit (scale * xy + origin * z, 1, z). Test the
 * whole target before tiling/scissoring. There is no far clip plane. */
typedef struct { float plane[5][4]; } RFrustum;

static inline RFrustum r_frustum(const float projection[4], const float row[3][4])
{
    RFrustum result;
    for (unsigned k = 0; k < 4; ++k) {
        for (unsigned a = 0; a < 2; ++a) {
            const float xy = projection[a] * row[a][k] + projection[a + 2] * row[2][k];
            result.plane[2 * a][k] = row[2][k] + xy;
            result.plane[2 * a + 1][k] = row[2][k] - xy;
        }
        result.plane[4][k] = row[2][k];
    }
    result.plane[4][3] -= 1;
    return result;
}

/* Camera-relative half units, as input to the view rotation. Reject only
 * if even the positive support corner misses one plane. Leave a guard for
 * rounding in the shader's different order of operations. */
static inline bool r_outside(const RFrustum *frustum, const float lo[3], const float hi[3])
{
    for (unsigned i = 0; i < 5; ++i) {
        const float *p = frustum->plane[i];
        float d = p[3], scale = SDL_fabsf(d);
        for (unsigned a = 0; a < 3; ++a) {
            d += p[a] * (p[a] < 0 ? lo[a] : hi[a]);
            scale += SDL_max(SDL_fabsf(lo[a]), SDL_fabsf(hi[a]));
        }
        if (d < -1.0f - scale * 0.0001f) return true;
    }
    return false;
}

typedef struct { uint32_t first, end; } RGap;
typedef struct { RGap *items; uint32_t count; } RGaps;

static inline void r_skip(RGaps *gaps, uint32_t first, uint32_t count)
{
    if (gaps->count && gaps->items[gaps->count - 1].end == first)
        gaps->items[gaps->count - 1].end += count;
    else
        gaps->items[gaps->count++] = (RGap){first, first + count};
}

/* Keep the resident index stream intact, including cockpit and semi offsets. */
static inline void r_draw_visible(SDL_GPURenderPass *pass, uint32_t first, uint32_t count, RGaps gaps)
{
    const uint32_t end = first + count;
    for (uint32_t i = 0; i < gaps.count; ++i) {
        const RGap gap = gaps.items[i];
        if (gap.first >= end) break;
        if (gap.end <= first) continue;
        if (gap.first > first) SDL_DrawGPUIndexedPrimitives(pass, gap.first - first, 1, first, 0, 0);
        first = gap.end;
    }
    if (first < end) SDL_DrawGPUIndexedPrimitives(pass, end - first, 1, first, 0, 0);
}

#endif
