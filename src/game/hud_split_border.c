/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_canvas.h"

void ship_hud_split_border(ShipHudWidgets *ctx)
{
    hud_sprite(ctx, ctx->resources->split_border_texture, ctx->layout->icon_position[ctx->mode],
               ctx->layout->icon_y[ctx->mode], 64, 32, HUD_SPLIT_BORDER);
}
