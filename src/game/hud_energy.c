/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"

void ship_hud_energy_advance(const Ship *ship, const Racer *racer, int32_t energy, HudBlink *blink)
{
    if ((racer->flags_0c & 0x200) && energy < 75 && !ship->autopilot_time_left && !(ship->flags & 1)) {
        if (blink->timer == -1) {
            blink->timer = 4;
            blink->on = 1;
        }
    } else {
        blink->timer = -1;
        blink->on = 0;
    }
    if (blink->timer > 0 && !--blink->timer) {
        blink->timer = 4;
        blink->on = (blink->on + 1) & 1;
    }
}

void ship_hud_energy_emit(ShipHudWidgets *ctx, int32_t energy, int32_t fraction, const HudBlink *blink)
{
    const ShipHudLayout *layout = ctx->layout;
    int32_t mode = ctx->mode;
    int32_t length = layout->energy_right[mode] - layout->energy_x[mode],
            fill = (100 - energy) * length / 100;
    const uint8_t red = blink->on ? 255 : 181, green = blink->on ? 255 : 140, blue = blink->on ? 255 : 132;
    hud_blend(ctx, HUD_ADD);
    for (int row = 5; row >= 4; --row)
        if (layout->energy_x[mode] + fill + 16 >= layout->dot_x[row][mode])
            hud_dot(ctx, row, red, green, blue);
    if (fill > 0)
        hud_dot(ctx, 3, red, green, blue);
    if (blink->on || blink->timer == -1) {
        if (!mode) {
            hud_text_begin(ctx);
            if ((blink->on ? energy : fraction) == 0) {
                ship_text_integer(ctx->text, 1, layout->hundred_x[mode], layout->hundred_y[mode], 7,
                                  1);
                ship_text_number(ctx->text, 0, 0, layout->energy_number_x[mode],
                                 layout->energy_number_y[mode], 7, 2);
            } else
                ship_text_number(ctx->text, 99 - energy, fraction % 100,
                                 layout->energy_number_x[mode], layout->energy_number_y[mode], 7,
                                 2);
            hud_text_end(ctx);
        }
        HudImage *texture = !mode ? ctx->resources->full_energy_textures[blink->on ? 1 : 0]
                                  : ctx->resources->compact_energy_textures[blink->on ? 0 : 1];
        int32_t x = layout->energy_x[mode], y = layout->energy_y[mode];
        hud_gauge(ctx, texture, x, y, length, mode ? 5 : 6, fill, SCENE_GAUGE_ENERGY);
    }
    hud_blend(ctx, HUD_HALF);
}

void ship_hud_energy(ShipHudWidgets *ctx, const Ship *ship, const Racer *racer, int32_t energy,
                     int32_t fraction, HudBlink *blink)
{
    ship_hud_energy_advance(ship, racer, energy, blink);
    ship_hud_energy_emit(ctx, energy, fraction, blink);
}
