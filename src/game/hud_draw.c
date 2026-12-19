/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "scene_overlay.h"

static void hud_tag(ShipHudWidgets *ctx, const char *text, int32_t x, int32_t y)
{
    ShipTextRenderer *t = ctx->text;
    t->next = (void *)ctx->renderer->packets;
    t->head = ctx->renderer->ot;
    ship_text_string(t, (const uint8_t *)text, x, y, 1, ctx->screen_mode, ctx->font_override);
    ctx->renderer->packets = (void *)t->next;
}

ShipHudPlan ship_hud_advance(ShipHudWidgets *ctx, const ShipHudFrame *frame, Ship *ships, Racer *racers,
                             Racer *racer, int32_t demo)
{
    ShipHudPlan plan = {.demo = demo == 1, .demo_shade = ctx->shade};
    const int32_t index = racer->ship_index, own = index == frame->link_target;
    ctx->mode = ctx->screen_mode == 2 ? (own ? 1 : 2) : ctx->screen_mode == 1 ? (own ? 3 : 4) : 0;
    ctx->shade = 128;
    if (ctx->disabled || frame->pause != -1)
        return plan;
    if (frame->view == 2) {
        plan.replay = !plan.demo;
        return plan;
    }
    if (frame->wrecks[index] != -1 || racer->f39c == frame->reverse_camera)
        return plan;

    /* The viewed racer owns the messages and banner, but the ship's row
     * owns the arrow and icon animations. They need not be the same row. */
    Ship *ship = &ships[index];
    Racer *row = &racers[index];
    HudBlink *energy = &ctx->resources->energy_icon_blinks[index];
    plan.racing = true;
    plan.messages = ship_hud_standing_advance(ctx->screen_mode, &frame->standing, racer);
    plan.lap_banner = ship_hud_lap_times_advance(ctx->mode, &frame->laps, racer);
    plan.arrow = ship_hud_rival_arrow_advance(&frame->rival, ships, index, row);
    ship_hud_energy_advance(ship, row, frame->energies[index], energy);
    plan.energy = *energy;
    plan.route = ship_hud_route_icon_advance(ctx->mode, &frame->route, ship, row,
                                             &ctx->resources->route_icon_blinks[index]);
    /* Retail compares branch with the pause value, -1 here: no branch. */
    if (frame->energies[index] < 100 && !(ship->flags & 8) && ship->section->branch == NULL &&
        ship->section->next->branch == NULL) {
        if ((int32_t)ship->hud_warning_draw_count > 20)
            plan.border = true;
        else
            ship->hud_warning_draw_count++;
    } else
        ship->hud_warning_draw_count = 0;
    return plan;
}

void ship_hud_emit(ShipHudWidgets *ctx, const ShipHudFrame *frame, const Ship *ships,
                   const Racer *racers, const Racer *racer, const ShipHudPlan *plan)
{
    const ShipHudLayout *layout = ctx->layout;
    ship_effect_drawmode(ctx->renderer, ctx->dither, 1, 0);
    if (plan->demo) {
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
                                  plan->demo_shade);
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_SCREEN);
    }
    if (plan->racing) {
        const int32_t index = racer->ship_index;
        const Ship *ship = &ships[index];
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_CENTER);
        ship_hud_pickup(ctx, ship, racer);
        ship_hud_standing_emit(ctx, &frame->standing, ships, racers, racer, plan->messages);
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_LEFT);
        ship_hud_lap_times_emit(ctx, &frame->laps, ship, plan->lap_banner);
        ship_hud_race_timer(ctx, ship, frame->laps.phase);
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_CENTER);
        ship_hud_rival_arrow_emit(ctx, plan->arrow);
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_BOTTOM_RIGHT);
        ship_hud_plate(ctx);
        ship_hud_energy_emit(ctx, frame->energies[index], frame->fractions[index], &plan->energy);
        ship_hud_pulse(ctx, ship, (int8_t)frame->setup->speed_class);
        ship_hud_bar_frames(ctx);
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_CENTER);
        ship_hud_route_icon_emit(ctx, plan->route);
        if (ship_scene_on) ship_scene_overlay_layout(SCENE_LAYOUT_TOP_LEFT);
        if (!plan->border)
            ship_hud_icon(ctx, ship, frame->timers5[index], frame->timers11[index]);
        else if (!ctx->screen_mode)
            ship_hud_border(ctx->renderer, ctx->mode);
        else
            ship_hud_split_border(ctx);
    } else if (plan->replay) {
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

void ship_hud_draw(ShipHudWidgets *ctx, const ShipHudFrame *frame, Ship *ships, Racer *racers,
                   Racer *racer, int32_t demo)
{
    const ShipHudPlan plan = ship_hud_advance(ctx, frame, ships, racers, racer, demo);
    ship_hud_emit(ctx, frame, ships, racers, racer, &plan);
}
