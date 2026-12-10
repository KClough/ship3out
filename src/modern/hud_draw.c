/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_widgets.h"
#include "effects.h"
#include "scene_overlay.h"

static void hud_tag(ShipHudWidgets *ctx, const char *text, int32_t x, int32_t y)
{
    ShipTextRenderer *t = ctx->text;
    t->next = (void *)ctx->renderer->packets;
    t->head = ctx->renderer->ot;
    ship_text_string(t, (const uint8_t *)text, x, y, 1, ctx->screen_mode, ctx->font_override);
    ctx->renderer->packets = (void *)t->next;
}

void ship_hud_draw(ShipHudWidgets *ctx, const ShipHudFrame *frame, Ship *ships, Racer *racers,
                   Racer *racer, int32_t demo)
{
    const ShipHudLayout *layout = ctx->layout;
    const int32_t index = racer->ship_index, own = index == frame->link_target;
    ship_effect_drawmode(ctx->renderer, ctx->dither, 1, 0);
    ctx->mode = ctx->screen_mode == 2 ? (own ? 1 : 2) : ctx->screen_mode == 1 ? (own ? 3 : 4) : 0;
    if (demo == 1) {
        static const int16_t top[4][2] = {{0, 0}, {512, 0}, {0, 50}, {512, 50}},
                             bottom[4][2] = {{0, 206}, {512, 206}, {0, 256}, {512, 256}};
        POLY_F4 *first = ship_effect_flat_quad(ctx->renderer, top, (CVECTOR){0, 0, 0, 0}, 0);
        POLY_F4 *second = ship_effect_flat_quad(ctx->renderer, bottom, (CVECTOR){0, 0, 0, 0}, 0);
        ship_renderer_link(ctx->renderer->ot, first);
        ship_overlay_flat(top, (CVECTOR){0, 0, 0, 0}, 0, false);
        ship_renderer_link(ctx->renderer->ot, second);
        ship_overlay_flat(bottom, (CVECTOR){0, 0, 0, 0}, 0, false);
        frame->extended->base.head = ctx->renderer->ot;
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_LEFT);
        ship_text_extended_string(frame->extended, (const uint8_t *)layout->demo_tag, 28, 190, 8, 7,
                                  ctx->shade);
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_SCREEN);
    }
    ctx->shade = 128;
    if (frame->wrecks[index] == -1 && !ctx->disabled && frame->pause == -1 && frame->view != 2) {
        if (racer->f39c != frame->reverse_camera) {
            Ship *ship = &ships[index];
            Racer *row = &racers[index];
            if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_CENTER);
            ship_hud_pickup(ctx, ship, racer);
            ship_hud_standing(ctx, &frame->standing, ships, racers, racer);
            if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_LEFT);
            ship_hud_lap_times(ctx, &frame->laps, ship, racer);
            ship_hud_race_timer(ctx, ship, frame->laps.phase);
            if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_CENTER);
            ship_hud_rival_arrow(ctx, &frame->rival, ships, index, row);
            if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_RIGHT);
            ship_hud_plate(ctx);
            ship_hud_energy(ctx, ship, row, frame->energies[index], frame->fractions[index],
                            &ctx->resources->energy_icon_blinks[index]);
            ship_hud_pulse(ctx, ship, (int8_t)frame->setup->speed_class);
            ship_hud_bar_frames(ctx);
            if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_CENTER);
            ship_hud_route_icon(ctx, &frame->route, ship, row, &ctx->resources->route_icon_blinks[index]);
            if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_LEFT);
            /* Retail compares branch with the pause value, -1 here: no branch. */
            if (frame->energies[index] < 100 && !(ship->flags & 8) && ship->section->branch == NULL &&
                ship->section->next->branch == NULL) {
                if ((int32_t)ship->hud_warning_draw_count > 20) {
                    if (!ctx->screen_mode)
                        ship_hud_border(ctx->renderer, ctx->mode);
                    else
                        ship_hud_split_border(ctx);
                } else {
                    ship->hud_warning_draw_count++;
                    ship_hud_icon(ctx, ship, frame->timers5[index], frame->timers11[index]);
                }
            } else {
                ship->hud_warning_draw_count = 0;
                ship_hud_icon(ctx, ship, frame->timers5[index], frame->timers11[index]);
            }
        }
    } else if (!ctx->disabled && frame->pause == -1 && frame->view == 2 && demo != 1) {
        const int32_t x = layout->place_x[0], y = layout->place_y[0];
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_LEFT);
        if ((ctx->tick & 0x1f) > 16) {
            hud_tag(ctx, layout->replay_tag, x, y);
        } else {
            hud_tag(ctx, layout->bracket_open, x, y);
            hud_tag(ctx, layout->bracket_close, x + (ctx->screen_mode == 2 ? 32 : 38), y);
        }
    }
    if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_SCREEN);
    ship_effect_drawmode(ctx->renderer, ctx->dither, 1, 0);
}
