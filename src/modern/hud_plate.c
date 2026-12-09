/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_widgets.h"
#include "effects.h"
#include "scene_overlay.h"
void ship_hud_plate(ShipHudWidgets *ctx)
{
    const ShipHudLayout *layout = ctx->layout;
    int32_t mode = ctx->mode;
    POLY_FT4 *packet;
    if ((uint32_t)(mode - 1) >= 2)
        packet = ship_effect_texture_rect(ctx->renderer, ctx->resources->frame_textures[2],
                                          (int16_t)layout->plate_x[mode],
                                          (int16_t)layout->plate_y[mode], 64, 16, 0, 0, 0);
    else
        packet = ship_effect_texture_rect(ctx->renderer, ctx->resources->split_frame_textures[0],
                                          (int16_t)layout->split_plate_x[mode],
                                          (int16_t)layout->split_plate_y[mode], 64, 16, 0, 0, 0);
    ship_overlay_link_ft4(ctx->renderer->ot, packet);
}
