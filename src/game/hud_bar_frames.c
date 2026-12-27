/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_canvas.h"

void ship_hud_bar_frames(ShipHudWidgets *ctx)
{
    const ShipHudLayout *layout = ctx->layout;
    const ShipHudResources *resources = ctx->resources;
    const int32_t mode = ctx->mode;
    const int32_t thrust_width = layout->thrust_right[mode] - layout->thrust_x[mode];
    const int32_t energy_width = layout->energy_right[mode] - layout->energy_x[mode];
    const int full = (uint32_t)(mode - 1) >= 4;
    QuadTextureResource *bar = full ? resources->full_bar_textures[1] : resources->compact_bar_textures[1];
    QuadTextureResource *cap = full ? resources->full_energy_textures[2] : resources->compact_energy_textures[2];
    const int16_t thrust_x = (int16_t)layout->thrust_x[mode], thrust_y = (int16_t)layout->thrust_y[mode];
    const int16_t energy_x = (int16_t)layout->energy_x[mode], energy_y = (int16_t)layout->energy_y[mode];
    hud_sprite(ctx, bar, thrust_x + thrust_width, thrust_y, 16, 8, HUD_ADD);
    hud_sprite(ctx, cap, energy_x + energy_width, energy_y, 16, 8, HUD_ADD | HUD_BOTTOM_UP);
    hud_sprite(ctx, bar, thrust_x, thrust_y, thrust_width, full ? 8 : 7, HUD_ADD | HUD_SWATCH);
    hud_sprite(ctx, bar, energy_x, energy_y, energy_width, full ? 6 : 5, HUD_ADD | HUD_SWATCH);
}
