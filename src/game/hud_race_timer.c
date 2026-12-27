/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
void ship_hud_race_timer(ShipHudWidgets *ctx, const Ship *ship, int32_t race_phase)
{
    ship_hud_race_timer_emit(ctx, ship->race_time, race_phase);
}

void ship_hud_race_timer_emit(ShipHudWidgets *ctx, int32_t time, int32_t race_phase)
{
    const ShipHudLayout *layout = ctx->layout;
    const int32_t mode = ctx->mode;
    if (time < 0) time = 0;
    hud_text_begin(ctx);
    if (race_phase == 7)
        ship_text_race_time(ctx->text, -1, layout->timer_x[mode], layout->timer_y[mode], 1, -1,
                            ctx->screen_mode);
    else {
        const int32_t digit_mode = (uint32_t)(mode - 3) >= 2 ? 11 : 7;
        hud_digits(ctx, SCENE_HUD_RACE_CLOCK, SCENE_HUD_TIME, time,
                   layout->timer_x[mode], layout->timer_y[mode], ctx->screen_mode == 2 ? 15 : 1);
        hud_digits(ctx, SCENE_HUD_RACE_CLOCK, SCENE_HUD_FRACTION, time,
                   layout->hundredths_x[mode], layout->hundredths_y[mode], digit_mode);
    }
    hud_text_end(ctx);
    if ((uint32_t)(mode - 1) < 4)
        return;
    hud_sprite(ctx, ctx->resources->pickup_and_rival_textures[2], layout->timer_plate_x[mode],
               layout->timer_plate_y[mode], 32, 16, HUD_HALF);
    const unsigned windows = ctx->precise_clock && race_phase != 7 ? HUD_CLOCK_WINDOWS : 0;
    hud_sprite(ctx, ctx->resources->frame_textures[1], layout->timer_banner_x[mode],
               layout->timer_banner_y[mode], 64, 16, HUD_BOTTOM_UP | windows);
}
