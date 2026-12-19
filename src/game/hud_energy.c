/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "scene_overlay.h"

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
    CVECTOR color = blink->on ? (CVECTOR){255, 255, 255, 0} : (CVECTOR){181, 140, 132, 0};
    ship_effect_drawmode(ctx->renderer, ctx->dither, 1, 0);
    for (int row = 5; row >= 4; --row)
        if (layout->energy_x[mode] + fill + 16 >= layout->dot_x[row][mode])
            ship_hud_dot(ctx, row, color);
    if (fill > 0)
        ship_hud_dot(ctx, 3, color);
    if (blink->on || blink->timer == -1) {
        if (!mode) {
            ctx->text->next = (void *)ctx->renderer->packets;
            ctx->text->head = ctx->renderer->ot;
            if ((blink->on ? energy : fraction) == 0) {
                ship_text_integer(ctx->text, 1, layout->hundred_x[mode], layout->hundred_y[mode], 7,
                                  1);
                ship_text_number(ctx->text, 0, 0, layout->energy_number_x[mode],
                                 layout->energy_number_y[mode], 7, 2);
            } else
                ship_text_number(ctx->text, 99 - energy, fraction % 100,
                                 layout->energy_number_x[mode], layout->energy_number_y[mode], 7,
                                 2);
            ctx->renderer->packets = (void *)ctx->text->next;
        }
        const QuadTextureResource *texture = !mode
                                                 ? ctx->resources->full_energy_textures[blink->on ? 1 : 0]
                                                 : ctx->resources->compact_energy_textures[blink->on ? 0 : 1];
        int32_t x = layout->energy_x[mode], y = layout->energy_y[mode];
        POLY_FT4 *first = ship_effect_texture_rect(ctx->renderer, texture, (int16_t)x, (int16_t)y,
                                                   (int16_t)fill, mode ? 5 : 6, 1, 0, 1);
        POLY_FT4 *second = ship_effect_texture_rect(ctx->renderer, texture, (int16_t)(x + fill),
                                                    (int16_t)y, 16, 8, 1, 0, 0);
        ship_overlay_gauge(ctx->renderer->ot, first, SCENE_GAUGE_ENERGY, length, fill, false);
        ship_overlay_gauge(ctx->renderer->ot, second, SCENE_GAUGE_ENERGY, length, fill, true);
    }
    ship_effect_drawmode(ctx->renderer, ctx->dither, 0, 0);
}

void ship_hud_energy(ShipHudWidgets *ctx, const Ship *ship, const Racer *racer, int32_t energy,
                     int32_t fraction, HudBlink *blink)
{
    ship_hud_energy_advance(ship, racer, energy, blink);
    ship_hud_energy_emit(ctx, energy, fraction, blink);
}
