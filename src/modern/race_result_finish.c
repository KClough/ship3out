/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_result.h"
#include "ship_abort.h"
void ship_race_result_finish(const ShipRaceResult *ctx, const Ship *ships, const Racer *racers,
                             int32_t player, uint8_t laps)
{
    const int32_t label = ctx->menu.columns[0], value = ctx->menu.columns[3];
    const Ship *ship = &ships[player];
    const Racer *racer = &racers[player];
    if (laps > 5)
        abort(); /* five lap times */
    ship_menu_message(&ctx->menu, 9, label, ctx->menu.rows[0], 15);
    ship_text_signed(ctx->menu.text, racer->place, value, ctx->menu.rows[0], 15, 0, ctx->menu.link_mode);
    ship_menu_message(&ctx->menu, 11, label, ctx->menu.rows[1], 15);
    ship_text_extended_time(ctx->extended, ship->race_time, value, ctx->menu.rows[1], 16, 16, 1, ctx->shade, 0);
    for (int32_t lap = 0; lap < laps; ++lap) {
        const int32_t y = ctx->menu.rows[3 + lap];
        const uint32_t x = (uint32_t)label + (uint32_t)ship_menu_message(&ctx->menu, 6, label, y, 15);
        ship_text_signed(ctx->menu.text, lap + 1, (int32_t)(x + 12u), y, 15, 0, ctx->menu.link_mode);
        ship_text_extended_time(ctx->extended, ship->lap_times[lap], value, y, 16, 16, 1, ctx->shade, 0);
        if (racer->lap_best_marks[lap])
            ship_text_string(ctx->menu.text, ctx->best_mark, (int32_t)((uint32_t)value - 15u),
                             (int32_t)((uint32_t)y + 5u), 10, ctx->menu.link_mode, ctx->menu.font_override);
    }
}
