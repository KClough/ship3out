/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_widgets.h"
#include "hud_corners.h"
#include "effects.h"
#include "scene_overlay.h"
static void flip_quad(POLY_FT4 *quad)
{
    ShipHudCorners corners = {{quad->u0, quad->v0}, {quad->u1, quad->v1},
                              {quad->u2, quad->v2}, {quad->u3, quad->v3}};
    ship_hud_corners_flip(corners);
    quad->u0 = (uint8_t)corners[0][0];
    quad->v0 = (uint8_t)corners[0][1];
    quad->u1 = (uint8_t)corners[1][0];
    quad->v1 = (uint8_t)corners[1][1];
    quad->u2 = (uint8_t)corners[2][0];
    quad->v2 = (uint8_t)corners[2][1];
    quad->u3 = (uint8_t)corners[3][0];
    quad->v3 = (uint8_t)corners[3][1];
    ShipHudCorners points = {{quad->x0, quad->y0}, {quad->x1, quad->y1},
                             {quad->x2, quad->y2}, {quad->x3, quad->y3}};
    ship_hud_corners_flip(points);
    quad->x0 = points[0][0];
    quad->y0 = points[0][1];
    quad->x1 = points[1][0];
    quad->y1 = points[1][1];
    quad->x2 = points[2][0];
    quad->y2 = points[2][1];
    quad->x3 = points[3][0];
    quad->y3 = points[3][1];
}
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
    POLY_FT4 *quads[4] = {
        ship_effect_texture_rect(ctx->renderer, bar, (int16_t)(thrust_x + thrust_width), thrust_y,
                                 16, 8, 1, 1, 0),
        ship_effect_texture_rect(ctx->renderer, cap, (int16_t)(energy_x + energy_width), energy_y,
                                 16, 8, 1, 1, 0),
        ship_effect_texture_rect(ctx->renderer, bar, thrust_x, thrust_y, (int16_t)thrust_width,
                                 full ? 8 : 7, 1, 1, 1),
        ship_effect_texture_rect(ctx->renderer, bar, energy_x, energy_y, (int16_t)energy_width,
                                 full ? 6 : 5, 1, 1, 1),
    };
    flip_quad(quads[1]);
    for (unsigned i = 0; i < 4; ++i)
        ship_overlay_link_ft4(ctx->renderer->ot, quads[i]);
}
