/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "screen_overlay.h"
#include "effects.h"
#include "scene_overlay.h"
void ship_screen_fade(ShipRenderer *renderer, ShipScreenOverlay *state, int32_t dither)
{
    if (state->value < 0) {
        return;
    }
    int32_t value = state->value;
    const int clamped = state->step <= 0 && value >= 256;
    if (clamped) value = 255;
    uint8_t grey = (uint8_t)value;
    static const int16_t xy[4][2] = {{0, 0}, {512, 0}, {0, 256}, {512, 256}};
    ship_effect_drawmode(renderer, dither, 1, 0);
    POLY_F4 *quad = ship_effect_flat_quad(renderer, xy, (CVECTOR){grey, grey, grey, 0}, 1);
    ship_renderer_link(renderer->ot, quad);
    ship_effect_drawmode(renderer, 0, 2, 0);
    const bool fading_in = state->step < 0;
    ship_screen_fade_advance(state);
    /* R samples this ramp at each detached phase; G still draws the PAL value. */
    const uint8_t next = state->value < 0 ? 0 : state->value > 255 ? 255 : state->value;
    const CVECTOR target = {next, next, next, 0};
    ship_overlay_flat_next(xy, (CVECTOR){grey, grey, grey, 0}, 2, true,
                           fading_in ? &target : NULL);
}

void ship_screen_fade_advance(ShipScreenOverlay *state)
{
    if (state->value < 0) return;
    state->value = (int32_t)((uint32_t)state->value + (uint32_t)state->step);
    const int outcome = state->value >= 256 ? 1 : state->value < 0 ? 2 : 0;
    if (outcome == 1) {
        state->step = (int32_t)(0u - (uint32_t)state->step);
        state->value = 255;
        state->peaked = 1;
    } else if (outcome == 2) {
        state->value = -1;
        state->step = (int32_t)(0u - (uint32_t)state->step);
    }
}
