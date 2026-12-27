#ifndef SHIP_PSX_TRACK_POINT_H
#define SHIP_PSX_TRACK_POINT_H
#include <stdint.h>

/* pack.py writes little-endian X:Y:Z. Both views address the same live
 * points, including reflected X and the wave weapon's height changes. */
typedef union {
    struct __attribute__((packed)) { signed int vx:20, vy:24, vz:20; };
    struct __attribute__((packed)) { signed int x:20, y:24, z:20; };
    unsigned int words[2];
} PsxTrackPoint;
_Static_assert(sizeof(PsxTrackPoint) == 8 && _Alignof(PsxTrackPoint) == 4, "packed PSX track point");

/* Only bits 1..16 survive the half-scale into a GTE vector. Higher
 * coordinate bits, sign extension and carries into them are discarded.
 * Read both packed words before writing any scratchpad halfwords. */
static inline void psx_translate_point(const PsxTrackPoint *point, uint32_t tx, uint32_t ty,
                                       uint32_t tz, int16_t *x, int16_t *y, int16_t *z)
{
    const uint32_t lo = point->words[0], hi = point->words[1];
    *x = (lo + tx) >> 1;
    *y = (((lo >> 20) | (hi << 12)) + ty) >> 1;
    *z = ((hi >> 12) + tz) >> 1;
}

#endif
