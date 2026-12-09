#ifndef SHIP_MODERN_HUD_WIDGETS_INTERNAL_H
#define SHIP_MODERN_HUD_WIDGETS_INTERNAL_H
#include <libgte.h>
#include "hud_widgets.h"
#include "effects.h"
static inline void ship_hud_dot(ShipHudWidgets *ctx, unsigned row, CVECTOR color)
{
    int16_t x = ctx->layout->dot_x[row][ctx->mode], y = ctx->layout->dot_y[row][ctx->mode];
    const int16_t xy[4][2] = {{x, y}, {x + 2, y}, {x, y + 1}, {x + 2, y + 1}};
    ship_renderer_link(ctx->renderer->ot, ship_effect_flat_quad(ctx->renderer, xy, color, true));
}
#endif