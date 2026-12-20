/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "scene_overlay.h"
#include "racer_effects.h"

ShipHudMessages ship_hud_standing_advance(int32_t link, const ShipHudStanding *race, Racer *racer)
{
    ShipHudMessages messages = {0};
    if (link == 0 && racer->ship_index != race->target && (race->clock & 0x1f) >= 17) {
        if (racer->lap_mark_flash_timer != 0) {
            messages.lap_mark = true;
            racer->lap_mark_flash_timer -= 3;
        }
        if (racer->final_lap_flash_timer > 0) {
            messages.final_lap = true;
            racer->final_lap_flash_timer -= 3;
        }
    }
    return messages;
}

ShipHudPosition ship_hud_position(const ShipHudWidgets *ctx, const ShipHudStanding *race,
                                  const Ship *ships, const Racer *racers, const Racer *racer)
{
    const int32_t viewer = racer->ship_index;
    ShipHudPosition pos = {
        .show_score = race->phase == 8 && (race->game_type == 3 || race->game_type == 1),
        .checkpoints = (race->checkpoints || race->phase == 8) && race->phase != 7,
        .checkpoint = racer->checkpoint_time_remaining,
    };
    if (pos.show_score) pos.score = (int32_t)(race->scores[viewer] & 0xffff7fffu);
    if (race->phase == 7) {
        pos.place = race->tallies[viewer];
        pos.field = race->tallies[0x1e];
        pos.place_mode = 1;
        return pos;
    }
    pos.place = racer->place;
    bool blink = (race->selection_mode != 2 || ctx->screen_mode != 0) && (race->clock & 0x1f) >= 23;
    for (int32_t i = 0; i < 15; ++i) {
        if (!(ships[i].flags_ec & 0x8000)) ++pos.field;
        if (blink && i != viewer && ship_racer_type_zero(racers, i) && !racers[i].destroyed &&
            racers[i].place < pos.place)
            blink = false;
    }
    if (!blink)
        pos.place_mode = pos.place < 4 && (race->phase == 0 || race->phase == 6 || race->phase == 8) ? 4 : 1;
    if (pos.checkpoints && (pos.checkpoint >= 1000 || pos.checkpoint == 0) && (uint32_t)(ctx->mode - 1) >= 2) {
        const int32_t flash = ctx->resources->standing_flash_timers[viewer];
        pos.check_mode = flash == 0 || (flash & 0xf) >= 8 ? 9 : 7;
    }
    return pos;
}

void ship_hud_standing_emit(ShipHudWidgets *ctx, const ShipHudPosition *pos, const uint8_t *const *strings,
                            ShipHudMessages messages)
{
    const ShipHudLayout *layout = ctx->layout;
    ShipTextRenderer *text = ctx->text;
    const int32_t mode = ctx->mode, link = ctx->screen_mode;
    text->next = (void *)ctx->renderer->packets;
    text->head = ctx->renderer->ot;
    if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_LEFT);
    if (pos->show_score)
        ship_text_signed(text, pos->score, layout->score_x[mode], layout->score_y[mode], 15, 2, link);
    if (pos->place_mode)
        ship_text_signed(text, pos->place, layout->place_x[mode], layout->place_y[mode], pos->place_mode, 2, link);
    ship_text_signed(text, pos->field, layout->field_x[mode], layout->field_y[mode], 5, 2, link);
    ctx->renderer->packets = (void *)text->next;
    POLY_FT4 *first, *second;
    if ((uint32_t)(mode - 1) >= 2) {
        first = ship_effect_texture_rect(ctx->renderer, ctx->resources->frame_textures[3],
                                         (int16_t)layout->standing_x[mode], (int16_t)layout->standing_y[mode],
                                         64, 16, 0, 0, 0);
        second = ship_effect_texture_rect(ctx->renderer, ctx->resources->frame_textures[4],
                                          (int16_t)layout->standing_frame_x[mode],
                                          (int16_t)layout->standing_frame_y[mode], 64, 16, 1, 1, 0);
    } else {
        first = ship_effect_texture_rect(ctx->renderer, ctx->resources->split_frame_textures[2],
                                         (int16_t)layout->split_standing_frame_x[mode],
                                         (int16_t)layout->split_standing_frame_y[mode], 64, 16, 1, 1, 0);
        second = ship_effect_texture_rect(ctx->renderer, ctx->resources->split_frame_textures[1],
                                          (int16_t)layout->split_standing_x[mode],
                                          (int16_t)layout->split_standing_y[mode], 64, 16, 0, 0, 0);
    }
    ship_overlay_link_ft4(ctx->renderer->ot, first);
    ship_overlay_link_ft4(ctx->renderer->ot, second);
    if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_RIGHT);
    text->next = (void *)ctx->renderer->packets;
    const uint8_t *check = (const uint8_t *)layout->check_label;
    const int label = (uint32_t)(mode - 1) >= 2;
    if (pos->checkpoints) {
        const int16_t time = pos->checkpoint;
        int show;
        if (time >= 1000 || time == 0) {
            show = 1;
        } else {
            if (label)
                ship_text_string(text, check, layout->check_x[mode], layout->check_y[mode], 7, link,
                                 ctx->font_override);
            show = time >= 500 ? (int16_t)(time % 100) >= 51 : (int16_t)(time % 50) >= 26;
        }
        if (show) {
            if (ship_scene_on)
                ship_text_hud_digits(text, SCENE_HUD_CHECK_CLOCK, SCENE_HUD_TIME, time,
                    layout->check_time_x[mode], layout->check_time_y[mode], link == 2 ? 15 : 1);
            ship_text_race_time(text, time, layout->check_time_x[mode], layout->check_time_y[mode], 1, -1,
                                link);
            if (ship_scene_on)
                ship_text_hud_digits(text, SCENE_HUD_CHECK_CLOCK, SCENE_HUD_FRACTION, time,
                    layout->check_hundredths_x[mode], layout->check_hundredths_y[mode], 7);
            ship_text_signed(text, (int16_t)(time % 100), layout->check_hundredths_x[mode],
                             layout->check_hundredths_y[mode], 7, 2, link);
            if (ship_scene_on) ship_text_hud_end();
        }
        if (pos->check_mode)
            ship_text_string(text, check, layout->check_x[mode], layout->check_y[mode],
                             pos->check_mode, link, ctx->font_override);
    } else
        ship_text_race_time(text, -1, layout->check_time_x[mode], layout->check_time_y[mode], 3, -1, link);
    if (link == 0) {
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_LEFT);
        if (messages.lap_mark)
            ship_text_string(text, strings[205], 28, 200, 18, link, ctx->font_override);
        if (messages.final_lap)
            ship_text_string(text, strings[327], 28, messages.lap_mark ? 180 : 200, 18,
                             link, ctx->font_override);
    }
    ctx->renderer->packets = (void *)text->next;
}

void ship_hud_standing(ShipHudWidgets *ctx, const ShipHudStanding *race, const Ship *ships,
                       const Racer *racers, Racer *racer)
{
    const ShipHudMessages messages = ship_hud_standing_advance(ctx->screen_mode, race, racer);
    const ShipHudPosition pos = ship_hud_position(ctx, race, ships, racers, racer);
    ship_hud_standing_emit(ctx, &pos, race->messages, messages);
}
