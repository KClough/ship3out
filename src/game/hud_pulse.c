/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "scene_overlay.h"
void ship_hud_pulse(ShipHudWidgets *ctx, const Ship *ship, int32_t control)
{
    ship_hud_pulse_emit(ctx, ship->update_displacement, ship->thrust_scalar, ship->base_max_thrust, control);
}

void ship_hud_pulse_emit(ShipHudWidgets *ctx, int32_t displacement, int32_t thrust_scalar,
                         int32_t maximum, int32_t control)
{
    const ShipHudLayout *layout = ctx->layout;
    int32_t mode = ctx->mode, width = layout->thrust_right[mode] - layout->thrust_x[mode];
    int32_t speed = (int32_t)((uint32_t)displacement << 5) / ctx->speed_scale;
    int32_t fill = thrust_scalar * width / maximum;
    if (fill > width)
        fill = width;
    int32_t thrust = speed / layout->thrust_divisors[control];
    if (thrust > 100)
        thrust = 100;
    thrust = thrust * width / 100;
    ship_effect_drawmode(ctx->renderer, ctx->dither, 1, 0);
    const int32_t levels[2] = {fill, thrust};
    const CVECTOR colors[2] = {{82, 189, 247, 0}, {115, 57, 74, 0}};
    for (unsigned i = 0; i < 2; ++i) {
        for (unsigned row = 1; row < 3; ++row)
            if (layout->thrust_x[mode] + levels[i] + 16 >= layout->dot_x[row][mode])
                ship_hud_dot(ctx, row, colors[i]);
        if (levels[i] > 0)
            ship_hud_dot(ctx, 0, colors[i]);
    }
    ship_effect_drawmode(ctx->renderer, ctx->dither, 0, 0);
    for (unsigned row = 0; row < 6; ++row)
        ship_hud_dot(ctx, row, (CVECTOR){33, 33, 33, 0});
    ship_effect_drawmode(ctx->renderer, ctx->dither, 1, 0);
    const QuadTextureResource *fill_texture, *thrust_texture;
    int32_t height;
    if ((uint32_t)(mode - 1) >= 2) {
        fill_texture = ctx->resources->full_bar_textures[0];
        thrust_texture = ctx->resources->full_thrust_textures[0];
        height = 8;
    } else {
        fill_texture = ctx->resources->compact_bar_textures[0];
        thrust_texture = ctx->resources->compact_thrust_textures[0];
        height = 7;
    }
    int32_t x = layout->thrust_x[mode], y = layout->thrust_y[mode];
    POLY_FT4 *quads[4];
    quads[0] = ship_effect_texture_rect(ctx->renderer, fill_texture, (int16_t)x, (int16_t)y,
                                        (int16_t)fill, height, 1, 0, 1);
    quads[1] = ship_effect_texture_rect(ctx->renderer, fill_texture, (int16_t)((uint16_t)x + fill),
                                        (int16_t)y, 16, 8, 1, 0, 0);
    quads[2] = ship_effect_texture_rect(ctx->renderer, thrust_texture, (int16_t)x, (int16_t)y,
                                        (int16_t)thrust, 6, 1, 0, 1);
    quads[3] = ship_effect_texture_rect(
        ctx->renderer, thrust_texture, (int16_t)((uint16_t)x + thrust), (int16_t)y, 16, 8, 1, 0, 0);
    const unsigned order[4] = {2, 3, 0, 1};
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned part = order[i];
        ship_overlay_gauge(ctx->renderer->ot, quads[part],
            part < 2 ? SCENE_GAUGE_THRUST : SCENE_GAUGE_SPEED, width,
            part < 2 ? fill : thrust, part & 1);
    }
    if (!mode) {
        ctx->text->next = (void *)ctx->renderer->packets;
        ctx->text->head = ctx->renderer->ot;
        int32_t doubled = speed * 3;
        if (ship_scene_on)
            ship_text_hud_digits(ctx->text, SCENE_HUD_SPEED, SCENE_HUD_DECIMAL, doubled,
                layout->speed_x[0], layout->speed_y[0], 7);
        ship_text_number(ctx->text, doubled / 100, doubled % 100, layout->speed_x[0],
                         layout->speed_y[0], 7, 3);
        if (ship_scene_on) ship_text_hud_end();
        ctx->renderer->packets = (void *)ctx->text->next;
    }
}
