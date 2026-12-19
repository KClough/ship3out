/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "screen_overlay.h"
#include "effects.h"
#include "scene_overlay.h"
void ship_screen_dim(ShipRenderer *renderer, ShipScreenOverlay *state, int32_t dither)
{
    if (state->value > 0) {
        static const int16_t xy[4][2] = {{0, 0}, {512, 0}, {0, 256}, {512, 256}};
        POLY_F4 *quad = ship_effect_flat_quad(renderer, xy, (CVECTOR){8, 8, 8, 0}, 1);
        ship_effect_drawmode(renderer, dither, 1, 0);
        ship_renderer_link(renderer->ot, quad);
        ship_effect_drawmode(renderer, 0, 0, 0);
        ship_overlay_flat(xy, (CVECTOR){8, 8, 8, 0}, 0, true);
    }
    ship_screen_dim_advance(state);
}

void ship_screen_dim_advance(ShipScreenOverlay *state)
{
    state->value = (int32_t)((uint32_t)state->value + (uint32_t)state->step);
    if (state->value >= 33) state->value = 32;
    if (state->value < 0) state->value = 0;
}
