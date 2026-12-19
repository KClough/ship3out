/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "scene_overlay.h"
#include <stdio.h>
#include "ship_abort.h"
static void lap_time(ShipHudWidgets *ctx, int32_t time, int32_t x, int32_t y, int32_t mode)
{
    ctx->text->next = (void *)ctx->renderer->packets;
    ctx->text->head = ctx->renderer->ot;
    ship_text_race_time(ctx->text, time, x, y, mode, mode, ctx->screen_mode);
    ctx->renderer->packets = (void *)ctx->text->next;
}
static void lap_mark(ShipHudWidgets *ctx, QuadTextureResource *texture, int32_t row, int32_t blend)
{
    const ShipHudLayout *layout = ctx->layout;
    ship_overlay_link_ft4(ctx->renderer->ot,
        ship_effect_texture_rect(ctx->renderer, texture,
                                 (int16_t)layout->lap_mark_x[row][ctx->mode],
                                 (int16_t)layout->lap_mark_y[row][ctx->mode], 16, 8, 1, blend, 0));
}

int16_t ship_hud_lap_times_advance(int32_t mode, const ShipHudLaps *race, Racer *racer)
{
    if (!mode || racer->lap_banner_timer <= 0 || race->phase == 7)
        return 0;
    return racer->lap_banner_timer--;
}

void ship_hud_lap_times_emit(ShipHudWidgets *ctx, const ShipHudLaps *race, const Ship *ship,
                             int16_t banner)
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
            const int32_t time = ship->lap_times[i];
            if (time == 0)
                lap_time(ctx, -1, x, y, 9);
            else {
                const bool current = time > 0 && i == (ship->lap_number ? ship->lap_number : 1) - 1;
                if (ship_scene_on && current)
                    ship_text_hud_digits(ctx->text, SCENE_HUD_RACE_CLOCK, SCENE_HUD_LAP, time, x, y, 7);
                lap_time(ctx, time, x, y, 7);
                if (ship_scene_on && current) ship_text_hud_end();
            }
            const int32_t lap = ship->lap_number;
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
    snprintf(text, sizeof text, layout->lap_format, ship->lap_number, race->laps);
    ctx->text->next = (void *)ctx->renderer->packets;
    ctx->text->head = ctx->renderer->ot;
    ship_text_string(ctx->text, (const uint8_t *)text, layout->lap_label_x[mode],
                     layout->lap_label_y[mode], 7, ctx->screen_mode, ctx->font_override);
    ctx->renderer->packets = (void *)ctx->text->next;
    if (banner < 128 || (banner & 15) >= 9) {
        /* The previous lap's time; retail reads outside the five times for
         * laps below 2 or above 6. */
        const int32_t previous = ship->lap_number - 2;
        if (previous < 0 || previous > 4)
            abort();
        lap_time(ctx, ship->lap_times[previous], layout->lap_last_x[mode], layout->lap_last_y[mode], 7);
    }
}

void ship_hud_lap_times(ShipHudWidgets *ctx, const ShipHudLaps *race, const Ship *ship, Racer *racer)
{
    const int16_t banner = ship_hud_lap_times_advance(ctx->mode, race, racer);
    ship_hud_lap_times_emit(ctx, race, ship, banner);
}
