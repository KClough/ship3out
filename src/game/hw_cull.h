/* Nintendo DS: whole-object rejection for the hardware geometry path. */
#ifndef SHIP_HW_CULL_H
#define SHIP_HW_CULL_H
#include <stdbool.h>
#include <stdint.h>
#include "wipe/gte.h"

typedef struct { int64_t zsum, zmax; } HwCullDepth;
/* Bounds are reused for consecutive views. Direct-mapped slots repeatedly
 * evict neighbouring strips on some circuits. Keep eight keys per set and
 * rotate only on misses. The caller still checks the geometry revision. */
typedef struct {
    const void *keys[16][8];
    uint8_t next[16];
} HwBoundsIndex;

static inline unsigned hw_bounds_slot(HwBoundsIndex *index, const void *key)
{
    unsigned set = ((uint32_t)(uintptr_t)key * 2654435761u) >> 28;
    const void **keys = index->keys[set];
    for (unsigned i = 0; i < 8; ++i)
        if (keys[i] == key) return set * 8 + i;
    unsigned slot = index->next[set]++ & 7;
    keys[slot] = key;
    return set * 8 + slot;
}

#ifdef SHIP_DS
/* Nintendo DS: the 32-bit case below as one out-of-line routine in ITCM,
 * corner by corner in registers (circuit_triangles.c). Same results. */
bool hw_cull_small(const Gte *g, const int32_t t[3], const int32_t lo[3], const int32_t hi[3],
                   int32_t near, int32_t width, int32_t height, HwCullDepth *depth);
#endif

static __attribute__((noinline)) bool hw_cull_wide(const Gte *g, const int64_t t[3], const int32_t lo[3],
                                                   const int32_t hi[3], int32_t near, int32_t width,
                                                   int32_t height, HwCullDepth *depth);

/* The eight corners of the box lo..hi, through the GTE's rotation and the
 * translation t, as the per-vertex projection would have tested them: a box
 * wholly behind the near plane, or with every corner in front and all of them
 * past one screen edge, is rejected (true). The edge tests multiply instead
 * of dividing and keep a pixel of slack, so they never reject more. */
static inline bool hw_cull_box(const Gte *g, const int64_t t[3], const int32_t lo[3], const int32_t hi[3],
                               int32_t near, int32_t width, int32_t height, HwCullDepth *depth)
{
    /* Rotations stay within 2.0 and the box within 16 bits, so every
     * product and sum fits 32 bits; the slow path keeps the rest exact. */
    bool small = t[0] > -(1 << 29) && t[0] < (1 << 29) && t[1] > -(1 << 29) && t[1] < (1 << 29) &&
                 t[2] > -(1 << 29) && t[2] < (1 << 29);
    for (unsigned c = 0; c < 3 && small; ++c) {
        if (lo[c] < -32768 || hi[c] > 32767) small = false;
        for (unsigned r = 0; r < 3; ++r)
            if (g->rt[r][c] > 8192 || g->rt[r][c] < -8192) small = false;
    }
#ifdef SHIP_DS
    if (small) {
        const int32_t t32[3] = {(int32_t)t[0], (int32_t)t[1], (int32_t)t[2]};
        return hw_cull_small(g, t32, lo, hi, near, width, height, depth);
    }
#else
    if (small) {
        int32_t a[3], b[3][3];
        for (unsigned r = 0; r < 3; ++r) {
            a[r] = 0;
            for (unsigned c = 0; c < 3; ++c) {
                const int32_t l = g->rt[r][c] * lo[c];
                a[r] += l;
                b[r][c] = g->rt[r][c] * hi[c] - l;
            }
        }
        const int32_t ox = g->ofx >> 16, oy = g->ofy >> 16, h = g->h;
        const int32_t right = width - ox + 1, left = -ox - 1, bottom = height - oy + 1, top = -oy - 1;
        unsigned common = 15;
        bool behind = true, all_front = true;
        int64_t zsum = 0; int32_t zmax = INT32_MIN;
        for (unsigned corner = 0; corner < 8; ++corner) {
            int32_t view[3];
            for (unsigned r = 0; r < 3; ++r) {
                int32_t m = a[r];
                if (corner & 1) m += b[r][0];
                if (corner & 2) m += b[r][1];
                if (corner & 4) m += b[r][2];
                view[r] = (int32_t)t[r] + (m >> 12);
            }
            zsum += view[2];
            if (view[2] > zmax) zmax = view[2];
            if (view[2] < near) { all_front = false; continue; }
            behind = false;
            const int32_t z = view[2];
            const int64_t x = (int64_t)view[0] * h, y = (int64_t)view[1] * h;
            common &= (unsigned)(x > (int64_t)right * z) | (unsigned)(x < (int64_t)left * z) << 1 |
                      (unsigned)(y > (int64_t)bottom * z) << 2 | (unsigned)(y < (int64_t)top * z) << 3;
        }
        depth->zsum = zsum; depth->zmax = zmax;
        return behind || (all_front && common);
    }
#endif
    return hw_cull_wide(g, t, lo, hi, near, width, height, depth);
}

static bool hw_cull_wide(const Gte *g, const int64_t t[3], const int32_t lo[3], const int32_t hi[3],
                         int32_t near, int32_t width, int32_t height, HwCullDepth *depth)
{
    int64_t a[3], b[3][3];
    for (unsigned r = 0; r < 3; ++r) {
        a[r] = 0;
        for (unsigned c = 0; c < 3; ++c) {
            const int64_t l = (int64_t)g->rt[r][c] * lo[c];
            a[r] += l;
            b[r][c] = (int64_t)g->rt[r][c] * hi[c] - l;
        }
    }
    const int32_t ox = g->ofx >> 16, oy = g->ofy >> 16, h = g->h;
    unsigned common = 15;
    bool behind = true, all_front = true;
    depth->zsum = 0;
    depth->zmax = INT64_MIN;
    for (unsigned corner = 0; corner < 8; ++corner) {
        int64_t view[3];
        for (unsigned r = 0; r < 3; ++r) {
            int64_t m = a[r];
            if (corner & 1) m += b[r][0];
            if (corner & 2) m += b[r][1];
            if (corner & 4) m += b[r][2];
            view[r] = t[r] + (m >> 12);
        }
        depth->zsum += view[2];
        if (view[2] > depth->zmax) depth->zmax = view[2];
        if (view[2] >= near) behind = false;
        if (view[2] < near) { all_front = false; continue; }
        if (view[2] > INT32_MAX || view[0] > INT32_MAX || view[0] < INT32_MIN || view[1] > INT32_MAX ||
            view[1] < INT32_MIN) { common = 0; continue; }
        const int32_t z = (int32_t)view[2];
        const int64_t x = (int64_t)(int32_t)view[0] * h, y = (int64_t)(int32_t)view[1] * h;
        common &= (unsigned)(x > (int64_t)(width - ox + 1) * z) | (unsigned)(x < (int64_t)(-ox - 1) * z) << 1 |
                  (unsigned)(y > (int64_t)(height - oy + 1) * z) << 2 | (unsigned)(y < (int64_t)(-oy - 1) * z) << 3;
    }
    return behind || (all_front && common);
}
#endif
