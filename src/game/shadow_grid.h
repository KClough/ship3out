/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_SHADOW_GRID_H
#define SHIP_SHADOW_GRID_H
#include "effects.h"
#include "gte_native.h"

/* Preserve the original 32-bit dot product, division and signed shift. */
static inline void shadow_ground(int32_t corners[4][3], const int32_t plane[3],
                                 const int32_t normal[3], int32_t magnitude)
{
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t dot = 0;
        for (unsigned a = 0; a < 3; ++a)
            dot += (uint32_t)(plane[a] - corners[i][a]) * normal[a];
        int32_t distance = (int32_t)(0u - dot) / magnitude;
        for (unsigned a = 0; a < 3; ++a)
            corners[i][a] -= (int32_t)((uint32_t)distance * normal[a]) >> 12;
    }
}

static inline bool shadow_project(Gte *g, const int32_t corners[4][3], const ViewObject *camera,
                                  int16_t screen[4][2], int32_t depth[3])
{
    for (unsigned j = 0; j < 4; ++j) {
        const unsigned i = (j + 3) & 3;
        ship_gte_vector(g, 0, (uint32_t)corners[i][0] + camera->x,
                           (uint32_t)corners[i][1] + camera->y,
                           (uint32_t)corners[i][2] + camera->z);
        gte_execute(g, 0x4a180001);
        if (i == 3 && (gte_read_ctrl(g, 31) & 0x80460000u)) return false;
        const uint32_t xy = gte_read_data(g, 14);
        screen[i][0] = xy;
        screen[i][1] = xy >> 16;
        if (i < 3) depth[i] = gte_read_data(g, 19);
    }
    return true;
}

static inline void shadow_grid(ShipEffects *ctx, const int16_t screen[4][2])
{
    int32_t left_x, middle_x, middle_y, center_x, left_mid_x, center_top_x, left_y, bottom_mid_y,
        right_y, right_mid_y, right_mid_x, right_x, bottom_mid_x, grid_temp0, grid_temp1,
        screen_x2 = screen[2][0], screen_y2, x44, y44;
    ctx->scratch[0] = screen[0][0];
    ctx->scratch[4] = screen[1][0];
    ctx->scratch[24] = screen[3][0];
    ctx->scratch[128] = screen[0][1];
    ctx->scratch[132] = screen[1][1];
    ctx->scratch[152] = screen[3][1];
    left_x = ctx->scratch[0];
    right_x = ctx->scratch[4];
    left_y = ctx->scratch[128];
    right_y = ctx->scratch[132];
    x44 = ctx->scratch[24];
    y44 = ctx->scratch[152];
    middle_x = (left_x + right_x) >> 1;
    middle_y = (left_y + right_y) >> 1;
    left_mid_x = (left_x + screen_x2) >> 1;
    right_mid_x = (right_x + x44) >> 1;
    right_mid_y = (right_y + y44) >> 1;
    bottom_mid_x = (screen_x2 + x44) >> 1;
    center_x = (left_mid_x + right_mid_x) >> 1;
    grid_temp0 = (left_x + middle_x) >> 1;
    grid_temp1 = (left_y + middle_y) >> 1;
    left_x = (left_x + left_mid_x) >> 1;
    center_top_x = middle_x + center_x;
    ctx->scratch[20] = screen_x2;
    screen_y2 = screen[2][1];
    center_top_x >>= 1;
    ctx->scratch[1] = grid_temp0;
    grid_temp0 = (left_mid_x + center_x) >> 1;
    ctx->scratch[5] = left_x;
    left_x = (left_x + center_top_x) >> 1;
    ctx->scratch[2] = middle_x;
    middle_x = (middle_x + right_x) >> 1;
    ctx->scratch[11] = grid_temp0;
    grid_temp0 = (middle_y + right_y) >> 1;
    right_x = (right_x + right_mid_x) >> 1;
    right_y = (right_y + right_mid_y) >> 1;
    ctx->scratch[7] = center_top_x;
    center_top_x = (center_top_x + right_x) >> 1;
    ctx->scratch[10] = left_mid_x;
    left_mid_x = (left_mid_x + screen_x2) >> 1;
    screen_x2 = (screen_x2 + bottom_mid_x) >> 1;
    ctx->scratch[130] = middle_y;
    ctx->scratch[14] = right_mid_x;
    ctx->scratch[142] = right_mid_y;
    ctx->scratch[22] = bottom_mid_x;
    ctx->scratch[12] = center_x;
    ctx->scratch[129] = grid_temp1;
    ctx->scratch[6] = left_x;
    ctx->scratch[3] = middle_x;
    ctx->scratch[131] = grid_temp0;
    ctx->scratch[9] = right_x;
    left_x = (left_y + screen_y2) >> 1;
    bottom_mid_y = (screen_y2 + y44) >> 1;
    middle_x = (left_x + right_mid_y) >> 1;
    left_y = (left_y + left_x) >> 1;
    middle_y = (middle_y + middle_x) >> 1;
    grid_temp0 = (left_x + middle_x) >> 1;
    ctx->scratch[133] = left_y;
    left_y = (left_y + middle_y) >> 1;
    ctx->scratch[148] = screen_y2;
    ctx->scratch[138] = left_x;
    ctx->scratch[150] = bottom_mid_y;
    ctx->scratch[140] = middle_x;
    ctx->scratch[135] = middle_y;
    ctx->scratch[139] = grid_temp0;
    grid_temp0 = (center_x + right_mid_x) >> 1;
    grid_temp1 = (middle_x + right_mid_y) >> 1;
    middle_y = (middle_y + right_y) >> 1;
    left_x = (left_x + screen_y2) >> 1;
    center_x = (center_x + bottom_mid_x) >> 1;
    middle_x = (middle_x + bottom_mid_y) >> 1;
    screen_y2 = (screen_y2 + bottom_mid_y) >> 1;
    ctx->scratch[134] = left_y;
    ctx->scratch[137] = right_y;
    ctx->scratch[15] = left_mid_x;
    left_mid_x = (left_mid_x + center_x) >> 1;
    ctx->scratch[143] = left_x;
    left_x = (left_x + middle_x) >> 1;
    right_mid_x = (right_mid_x + x44) >> 1;
    right_mid_y = (right_mid_y + y44) >> 1;
    bottom_mid_x = (bottom_mid_x + x44) >> 1;
    bottom_mid_y = (bottom_mid_y + y44) >> 1;
    ctx->scratch[17] = center_x;
    center_x = (center_x + right_mid_x) >> 1;
    ctx->scratch[145] = middle_x;
    middle_x = (middle_x + right_mid_y) >> 1;
    ctx->scratch[141] = grid_temp1;
    ctx->scratch[13] = grid_temp0;
    ctx->scratch[8] = center_top_x;
    ctx->scratch[136] = middle_y;
    ctx->scratch[21] = screen_x2;
    ctx->scratch[149] = screen_y2;
    ctx->scratch[16] = left_mid_x;
    ctx->scratch[144] = left_x;
    ctx->scratch[19] = right_mid_x;
    ctx->scratch[147] = right_mid_y;
    ctx->scratch[23] = bottom_mid_x;
    ctx->scratch[151] = bottom_mid_y;
    ctx->scratch[18] = center_x;
    ctx->scratch[146] = middle_x;
}

static inline void shadow_row(ShipEffects *ctx, POLY_FT4 *quads, unsigned row)
{
    for (unsigned col = 0; col < 4; ++col) {
        POLY_FT4 *packet = &quads[row * 4 + col];
        unsigned at = row * 5 + col;
        packet->x0 = ctx->scratch[at];
        packet->y0 = ctx->scratch[128 + at];
        packet->x1 = ctx->scratch[at + 1];
        packet->y1 = ctx->scratch[129 + at];
        packet->x2 = ctx->scratch[at + 5];
        packet->y2 = ctx->scratch[133 + at];
        packet->x3 = ctx->scratch[at + 6];
        packet->y3 = ctx->scratch[134 + at];
    }
}
#endif
