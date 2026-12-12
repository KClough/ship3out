#ifndef SHIP_CAMERA_PROJECTION_H
#define SHIP_CAMERA_PROJECTION_H

#include "renderer.h"

/* Retail world coordinates are halved before projection. Apply the vertical
 * aspect to the rotation, not to projected pixels or the camera origin. */
static inline void ship_world_projection(Gte *gte, const int16_t rotation[3][3],
                                         int32_t aspect, int32_t screen, int32_t distance)
{
    MATRIX matrix;
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 3; ++c)
            matrix.m[r][c] = r == 1 ? (int32_t)((uint32_t)rotation[r][c] * (uint32_t)aspect) >> 8 : rotation[r][c];
    gte_write_ctrl(gte, 26, screen);
    gte_write_ctrl(gte, 5, 0);
    gte_write_ctrl(gte, 6, 0);
    gte_write_ctrl(gte, 7, distance >> 1);
    for (unsigned i = 0; i < 5; ++i) gte_write_ctrl(gte, i, ship_matrix_rotation_word(&matrix, i));
}

#endif
