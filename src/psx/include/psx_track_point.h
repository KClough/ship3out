#ifndef SHIP_PSX_TRACK_POINT_H
#define SHIP_PSX_TRACK_POINT_H

/* pack.py writes little-endian X:Y:Z. Both views address the same live
 * points, including reflected X and the wave weapon's height changes. */
typedef union {
    struct __attribute__((packed)) { signed int vx:20, vy:24, vz:20; };
    struct __attribute__((packed)) { signed int x:20, y:24, z:20; };
    unsigned int words[2];
} PsxTrackPoint;
_Static_assert(sizeof(PsxTrackPoint) == 8 && _Alignof(PsxTrackPoint) == 4, "packed PSX track point");

#endif
