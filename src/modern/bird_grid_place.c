/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "ship_abort.h"
void ship_bird_grid_place(ShipBirds *birds, int32_t index, VECTOR heading, VECTOR across)
{
    /* 801733cc: one-based bird numbers on the starting grid. */
    static const uint8_t cells[8][8] = {
        {0, 0, 0, 1, 2, 0, 0, 0}, {0, 0, 3, 0, 0, 4, 0, 0}, {0, 5, 0, 0, 0, 0, 6, 0}, {7, 0, 0, 0, 0, 0, 0, 8},
        {0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 0},
    };
    int32_t row = -1, column = 0;
    for (int32_t r = 0; r < 8; ++r)
        for (int32_t c = 0; c < 8; ++c)
            if (cells[r][c] == (uint32_t)index + 1) {
                row = r;
                column = c - 3;
                break;
            }
    if (row < 0)
        abort();
    BirdEntry *bird = &birds->entries[index];
    const Section *section = bird->section;
    const uint32_t back = (uint32_t)row * 2048u, side = (uint32_t)column * 2048u;
    bird->x = section->pos[0] + ((int32_t)((0u - (uint32_t)heading.vx) * back) >> 12)
                               + ((int32_t)((uint32_t)across.vx * side) >> 12);
    bird->y = section->pos[1] - 0x3000 + ((int32_t)((0u - (uint32_t)heading.vy) * back) >> 12)
                                        + ((int32_t)((uint32_t)across.vy * side) >> 12);
    bird->z = section->pos[2] + ((int32_t)((0u - (uint32_t)heading.vz) * back) >> 12)
                               + ((int32_t)((uint32_t)across.vz * side) >> 12);
}
