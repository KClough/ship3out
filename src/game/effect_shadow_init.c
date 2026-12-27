/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
#include "heap.h"
#ifndef SHIP_NO_DISPLAY
ShipShadow *ship_effect_shadow_init(heap_blk *heap, const Ship ships[15],
                                    const QuadTextureResource *texture, bool alternate)
{
    ShipShadow *shadows = ship_heap_alloc_rear(heap, 15 * sizeof *shadows);
    uint8_t u[5], v[5];
    u[0] = texture->u_top_left[0];
    u[4] = texture->u_top_right[0];
    u[2] = (u[0] + u[4]) >> 1;
    u[1] = (u[0] + u[2]) >> 1;
    u[3] = (u[2] + u[4]) >> 1;
    v[0] = texture->v_top_left[0];
    v[4] = texture->v_bottom_left[0];
    v[2] = (v[0] + v[4]) >> 1;
    v[1] = (v[0] + v[2]) >> 1;
    v[3] = (v[2] + v[4]) >> 1;
    for (unsigned ship = 0; ship < 15; ++ship) {
        shadows[ship].intensity = 128;
        uint8_t offset = ships[ship].cls >= 4 || alternate ? 0x70 : 0;
        for (unsigned bank = 0; bank < 3; ++bank)
            for (unsigned row = 0; row < 4; ++row)
                for (unsigned col = 0; col < 4; ++col) {
                    POLY_FT4 *packet = &shadows[ship].quads[bank][row * 4 + col];
                    setPolyFT4(packet);
                    setSemiTrans(packet, 1);
                    packet->tpage = getTPage(0, 2, texture->pixel_x, texture->pixel_y);
                    packet->clut = alternate ? 0x78f2 : ((ships[ship].cls & 3) << 6) | 0x7832;
                    packet->r0 = packet->g0 = packet->b0 = 128;
                    packet->u0 = packet->u2 = u[col];
                    packet->u1 = packet->u3 = u[col + 1];
                    packet->v0 = packet->v1 = v[row] + offset;
                    packet->v2 = packet->v3 = v[row + 1] + offset;
                }
    }
    return shadows;
}
#endif
