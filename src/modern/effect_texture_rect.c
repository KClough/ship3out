/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"
POLY_FT4 *ship_effect_texture_rect(ShipRenderer *renderer, const QuadTextureResource *texture,
                                   int32_t x, int32_t y, int32_t width, int16_t height,
                                   int16_t semi, int16_t blend, int16_t flat)
{
    POLY_FT4 *packet = (void *)renderer->packets;
    renderer->packets += sizeof *packet;
    setPolyFT4(packet);
    setSemiTrans(packet, semi);
    packet->tpage = getTPage(0, blend & 3, texture->pixel_x, texture->pixel_y);
    packet->clut = texture->header.component_2_or_clut;
    packet->u0 = texture->u_top_left[0];
    packet->v0 = texture->v_top_left[0];
    if (!flat) {
        packet->u1 = texture->u_top_right[0] + 1;
        packet->v1 = texture->v_top_right[0];
        packet->u2 = texture->u_bottom_left[0];
        packet->v2 = texture->v_bottom_left[0] + 1;
        packet->u3 = texture->u_bottom_right[0] + 1;
        packet->v3 = texture->v_bottom_right[0] + 1;
    } else {
        packet->u1 = texture->u_top_left[0] + 1;
        packet->v1 = texture->v_top_left[0];
        packet->u2 = texture->u_top_left[0];
        packet->v2 = texture->v_top_left[0] + 1;
        packet->u3 = texture->u_top_left[0] + 1;
        packet->v3 = texture->v_top_left[0] + 1;
    }
    packet->x0 = packet->x2 = (int16_t)x;
    packet->y0 = packet->y1 = (int16_t)y;
    packet->x1 = packet->x3 = (int16_t)x + (int16_t)width;
    packet->y2 = packet->y3 = (int16_t)y + height;
    packet->r0 = packet->g0 = packet->b0 = 128;
    return packet;
}
