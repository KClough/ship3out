/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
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
    hud_blend(ctx, HUD_ADD);
    const int32_t levels[2] = {fill, thrust};
    const uint8_t colors[2][3] = {{82, 189, 247}, {115, 57, 74}};
    for (unsigned i = 0; i < 2; ++i) {
        for (unsigned row = 1; row < 3; ++row)
            if (layout->thrust_x[mode] + levels[i] + 16 >= layout->dot_x[row][mode])
                hud_dot(ctx, row, colors[i][0], colors[i][1], colors[i][2]);
        if (levels[i] > 0)
            hud_dot(ctx, 0, colors[i][0], colors[i][1], colors[i][2]);
    }
    hud_blend(ctx, HUD_HALF);
    for (unsigned row = 0; row < 6; ++row)
        hud_dot(ctx, row, 33, 33, 33);
    hud_blend(ctx, HUD_ADD);
    HudImage *fill_texture, *thrust_texture;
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
    hud_gauge(ctx, thrust_texture, x, y, width, 6, thrust, SCENE_GAUGE_SPEED);
    hud_gauge(ctx, fill_texture, x, y, width, height, fill, SCENE_GAUGE_THRUST);
    if (!mode) {
        hud_text_begin(ctx);
        hud_digits(ctx, SCENE_HUD_SPEED, SCENE_HUD_DECIMAL, speed * 3, layout->speed_x[0], layout->speed_y[0], 7);
        hud_text_end(ctx);
    }
}
