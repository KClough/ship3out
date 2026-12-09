/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_texture_quad(ShipRenderer *ctx, const int16_t xy[4][2], int32_t depth,
                              CVECTOR color, bool semi, const QuadTextureResource *texture)
{
    POLY_FT4 *p = (void *)ctx->packets;
    ctx->packets += sizeof *p;
    setPolyFT4(p);
    setSemiTrans(p, semi);
    setRGB0(p, color.r, color.g, color.b);
    setXY4(p, xy[0][0], xy[0][1], xy[1][0], xy[1][1], xy[2][0], xy[2][1], xy[3][0], xy[3][1]);
    p->u0 = texture->u_top_left[0];
    p->v0 = texture->v_top_left[0];
    p->u1 = texture->u_top_right[0];
    p->v1 = texture->v_top_right[0];
    p->u2 = texture->u_bottom_left[0];
    p->v2 = texture->v_bottom_left[0];
    p->u3 = texture->u_bottom_right[0];
    p->v3 = texture->v_bottom_right[0];
    p->clut = texture->header.component_2_or_clut;
    p->tpage =
        semi ? getTPage(texture->header.component_0_or_depth, 1, texture->pixel_x, texture->pixel_y)
             : texture->header.component_1_or_tpage;
    ship_renderer_link(ctx->ot + (depth >> 6), p);
}
