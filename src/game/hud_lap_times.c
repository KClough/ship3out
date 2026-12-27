/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include <stdio.h>
#include "ship_abort.h"
static void lap_time(ShipHudWidgets *ctx, int32_t time, int32_t x, int32_t y, int32_t mode)
{
    ship_text_race_time(hud_text_begin(ctx), time, x, y, mode, mode, ctx->screen_mode);
    hud_text_end(ctx);
}
static void lap_mark(ShipHudWidgets *ctx, HudImage *texture, int32_t row, int32_t blend)
{
    const ShipHudLayout *layout = ctx->layout;
    hud_sprite(ctx, texture, layout->lap_mark_x[row][ctx->mode], layout->lap_mark_y[row][ctx->mode],
               16, 8, blend ? HUD_ADD : HUD_HALF);
}

int16_t ship_hud_lap_times_advance(int32_t mode, const ShipHudLaps *race, Racer *racer)
{
    if (!mode || racer->lap_banner_timer <= 0 || race->phase == 7)
        return 0;
    return racer->lap_banner_timer--;
}

void ship_hud_lap_times_emit(ShipHudWidgets *ctx, const ShipHudLaps *race, const int32_t times[5],
                             int32_t lap, int16_t banner)
{
    const ShipHudLayout *layout = ctx->layout;
    QuadTextureResource *const *marks = ctx->resources->lap_time_marker_textures;
    const int32_t mode = ctx->mode;
    if (mode == 0) {
        /* Five lap times and five marker rows: more laps would read other
         * ship fields and layout rows. */
        if (race->laps > 5)
            abort();
        for (int32_t i = 0; i < race->laps; ++i) {
            const int32_t x = layout->lap_time_x[i][mode], y = layout->lap_time_y[i][mode];
            if (race->phase == 7) {
                lap_time(ctx, -1, x, y, 9);
                lap_mark(ctx, marks[2], i, 1);
                continue;
            }
            const int32_t time = times[i];
            if (time == 0)
                lap_time(ctx, -1, x, y, 9);
            else {
                const bool current = time > 0 && i == (lap ? lap : 1) - 1;
                if (current) {
                    hud_text_begin(ctx);
                    hud_digits(ctx, SCENE_HUD_RACE_CLOCK, SCENE_HUD_LAP, time, x, y, 7);
                    hud_text_end(ctx);
                } else
                    lap_time(ctx, time, x, y, 7);
            }
            if (i == lap - 1 || (i == 0 && lap == 0 && race->replay == 1))
                lap_mark(ctx, marks[0], i, 0);
            else if (lap - 1 < i)
                lap_mark(ctx, marks[2], i, 1);
            else
                lap_mark(ctx, marks[1], i, 0);
        }
        return;
    }
    if (!banner)
        return;
    char text[32];
    snprintf(text, sizeof text, layout->lap_format, lap, race->laps);
    hud_label(ctx, (const uint8_t *)text, layout->lap_label_x[mode], layout->lap_label_y[mode], 7);
    if (banner < 128 || (banner & 15) >= 9) {
        /* The previous lap's time; retail reads outside the five times for
         * laps below 2 or above 6. */
        const int32_t previous = lap - 2;
        if (previous < 0 || previous > 4)
            abort();
        lap_time(ctx, times[previous], layout->lap_last_x[mode], layout->lap_last_y[mode], 7);
    }
}

void ship_hud_lap_times(ShipHudWidgets *ctx, const ShipHudLaps *race, const Ship *ship, Racer *racer)
{
    const int16_t banner = ship_hud_lap_times_advance(ctx->mode, race, racer);
    ship_hud_lap_times_emit(ctx, race, ship->lap_times, ship->lap_number, banner);
}
