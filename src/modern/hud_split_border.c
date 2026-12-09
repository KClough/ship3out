/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_widgets.h"
#include "effects.h"
#include "scene_overlay.h"
void ship_hud_split_border(ShipHudWidgets *ctx)
{
    const QuadTextureResource *texture = ctx->resources->split_border_texture;
    POLY_FT4 *packet = ship_effect_texture_rect(
        ctx->renderer, texture, (int16_t)ctx->layout->icon_position[ctx->mode],
        (int16_t)ctx->layout->icon_y[ctx->mode], 64, 32, 0, 0, 0);
    packet->u0 = texture->u_top_left[0];
    packet->v0 = texture->v_top_left[0];
    packet->u1 = texture->u_top_right[0];
    packet->v1 = texture->v_top_right[0];
    packet->u2 = texture->u_bottom_left[0];
    packet->v2 = texture->v_bottom_left[0] + 1;
    packet->u3 = texture->u_bottom_right[0];
    packet->v3 = texture->v_bottom_right[0] + 1;
    ship_overlay_link_ft4(ctx->renderer->ot, packet);
}
