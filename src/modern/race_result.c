/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_result.h"
#include "racer_effects.h"
void ship_race_result(const ShipRaceResult *ctx, const RosterEntry *setup, const Ship *ships,
                      const Racer *racers, const Racer *viewed, int32_t player, uint8_t laps)
{
    const int32_t *rows = ctx->menu.rows;
    uint32_t x = (uint32_t)ctx->menu.columns[0];
    if (ctx->menu.link_mode == 0 && viewed->held_pad_kind) {
        switch (racers[player].destroyed) {
        case 1:
        case 5:
            ship_race_result_finish(ctx, ships, racers, player, laps);
            return;
        case 3: {
            const int8_t count = ships[player].lap_number;
            x += (uint32_t)ship_menu_message(&ctx->menu, 3, (int32_t)x, rows[1], 15) + 12u;
            x += (uint32_t)ship_menu_message(&ctx->menu, 6, (int32_t)x, rows[1], 15) + 6u;
            ship_text_signed(ctx->menu.text, count ? count : 1, (int32_t)x, rows[1], 15, 0, ctx->menu.link_mode);
            break;
        }
        case 4:
            ship_menu_message(&ctx->menu, 4, (int32_t)x, rows[1], 15);
            break;
        default:
            return;
        }
        x = (uint32_t)ctx->menu.columns[0];
        x += (uint32_t)ship_menu_message(&ctx->menu, 201, (int32_t)x, rows[2], 15);
        if ((ctx->clock & 63) >= 33)
            ship_text_string(ctx->menu.text, ctx->cursor, (int32_t)x, rows[2], 15, ctx->menu.link_mode, ctx->menu.font_override);
        return;
    }
    for (int32_t index = 0; index < 15; ++index) {
        const Racer *racer = &racers[index];
        if (!ship_racer_type_zero_mode_one(racers, index) || !racer->held_pad_kind)
            continue;
        ship_text_extended_string(ctx->extended, (const uint8_t *)(index == player ? setup->local_p1_name : setup->local_p2_name), (int32_t)x,
                                  rows[1], 16, 0, ctx->shade);
        if (racer->destroyed == 4) {
            ship_menu_message(&ctx->menu, 202, (int32_t)x, rows[3], 15);
        } else if (racer->destroyed == 3) {
            ship_menu_message(&ctx->menu, 203, (int32_t)x, rows[3], 15);
        } else {
            ship_menu_message(&ctx->menu, 204, (int32_t)x, rows[3], 15);
            ship_menu_message(&ctx->menu, 9, (int32_t)x, rows[5], 15);
            ship_text_extended_integer(ctx->extended, racer->place, (int32_t)x, rows[6], 16, 0, 128, 0);
            ship_menu_message(&ctx->menu, 11, (int32_t)x, rows[7], 15);
            ship_text_extended_time(ctx->extended, ships[index].race_time, (int32_t)x, rows[8], 16, 16, 1,
                                    ctx->shade, 0);
        }
        x += 256u;
    }
}
