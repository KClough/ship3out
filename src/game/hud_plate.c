/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_canvas.h"

void ship_hud_plate(ShipHudWidgets *ctx)
{
    const ShipHudLayout *layout = ctx->layout;
    const int32_t mode = ctx->mode;
    if ((uint32_t)(mode - 1) >= 2)
        hud_sprite(ctx, ctx->resources->frame_textures[2], layout->plate_x[mode],
                   layout->plate_y[mode], 64, 16, HUD_OPAQUE);
    else
        hud_sprite(ctx, ctx->resources->split_frame_textures[0], layout->split_plate_x[mode],
                   layout->split_plate_y[mode], 64, 16, HUD_OPAQUE);
}
