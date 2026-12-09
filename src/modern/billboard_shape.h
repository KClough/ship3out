#ifndef SHIP_MODERN_BILLBOARD_SHAPE_H
#define SHIP_MODERN_BILLBOARD_SHAPE_H

#include <libgte.h>
#include <stdint.h>

/* Offsets are in the camera plane, in the same corner order as the UVs. */
static inline void ship_billboard_shape(int16_t width, int16_t height, int32_t turn,
                                       int32_t aspect, int32_t xy[4][2])
{
    const int32_t cosine = rcos(turn), sine = rsin(turn);
    const int32_t a = (cosine * (width >> 2)) >> 12;
    const int32_t b = (sine * (width >> 2)) >> 12;
    const int32_t c = (cosine * (height >> 2)) >> 12;
    const int32_t d = (sine * (height >> 2)) >> 12;
    const int32_t xx[4] = {-a-d, a-d, d-a, a+d};
    const int32_t yy[4] = {c-b, b+c, b+c, b-c};
    for (unsigned k = 0; k < 4; k++) {
        const int32_t y = (int32_t)(uint32_t)((int64_t)yy[k] * aspect) >> 8;
        xy[k][0] = xx[k];
        xy[k][1] = k == 2 ? -y : y;
    }
}

#endif
