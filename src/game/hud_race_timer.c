/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "hud_corners.h"
#include "scene_overlay.h"

static void precise_banner(const POLY_FT4 *p)
{
    // The inverse font reveals the road through two windows baked into this banner.
    // Repeat the second window without moving the outer edges of the panel.
    static const int16_t slices[][3] = {{0, 0, 24}, {24, 12, 12}, {36, 36, 28}};
    const uint8_t u_span = p->u1 - p->u0;
    SceneOverlay draw = { .corners = 4, .xy = {{0, p->y0}, {0, p->y1}, {0, p->y2}, {0, p->y3}} };
    ship_overlay_ft4_material(&draw, p);
    for (unsigned i = 0; i < sizeof slices / sizeof slices[0]; ++i) {
        const int x = slices[i][0], u = slices[i][1], width = slices[i][2];
        const uint8_t left = p->u0 + u * u_span / 64;
        const uint8_t right = p->u0 + (u + width) * u_span / 64;
        draw.xy[0][0] = draw.xy[2][0] = p->x0 + x;
        draw.xy[1][0] = draw.xy[3][0] = p->x0 + x + width;
        draw.uv[0] = left | (uint16_t)p->v0 << 8;
        draw.uv[1] = right | (uint16_t)p->v1 << 8;
        draw.uv[2] = left | (uint16_t)p->v2 << 8;
        draw.uv[3] = right | (uint16_t)p->v3 << 8;
        ship_scene_overlay(&draw, NULL);
    }
}

void ship_hud_race_timer(ShipHudWidgets *ctx, const Ship *ship, int32_t race_phase)
{
    ship_hud_race_timer_emit(ctx, ship->race_time, race_phase);
}

void ship_hud_race_timer_emit(ShipHudWidgets *ctx, int32_t time, int32_t race_phase)
{
    const ShipHudLayout *layout = ctx->layout;
    const int32_t mode = ctx->mode;
    if (time < 0) time = 0;
    ctx->text->next = (void *)ctx->renderer->packets;
    ctx->text->head = ctx->renderer->ot;
    if (race_phase == 7)
        ship_text_race_time(ctx->text, -1, layout->timer_x[mode], layout->timer_y[mode], 1, -1,
                            ctx->screen_mode);
    else {
        const int32_t digit_mode = (uint32_t)(mode - 3) >= 2 ? 11 : 7;
        if (ship_scene_on)
            ship_text_hud_digits(ctx->text, SCENE_HUD_RACE_CLOCK, SCENE_HUD_TIME, time,
                layout->timer_x[mode], layout->timer_y[mode], ctx->screen_mode == 2 ? 15 : 1);
        ship_text_race_time(ctx->text, time, layout->timer_x[mode], layout->timer_y[mode], 1, -1,
                            ctx->screen_mode);
        if (ship_scene_on)
            ship_text_hud_digits(ctx->text, SCENE_HUD_RACE_CLOCK, SCENE_HUD_FRACTION, time,
                layout->hundredths_x[mode], layout->hundredths_y[mode], digit_mode);
        /* Hundredths: always two digits (codes 26.. are digits). */
        const int32_t hundredths = time % 100;
        int32_t x = layout->hundredths_x[mode];
        x = ship_text_glyph(ctx->text, 26 + hundredths / 10, x, layout->hundredths_y[mode], digit_mode);
        ship_text_glyph(ctx->text, 26 + hundredths % 10, x, layout->hundredths_y[mode], digit_mode);
        if (ship_scene_on) ship_text_hud_end();
    }
    ctx->renderer->packets = (void *)ctx->text->next;
    if ((uint32_t)(mode - 1) < 4)
        return;
    ship_overlay_link_ft4(ctx->renderer->ot,
        ship_effect_texture_rect(ctx->renderer, ctx->resources->pickup_and_rival_textures[2],
                                 (int16_t)layout->timer_plate_x[mode],
                                 (int16_t)layout->timer_plate_y[mode], 32, 16, 1, 0, 0));
    POLY_FT4 *banner = ship_effect_texture_rect(ctx->renderer, ctx->resources->frame_textures[1],
                                                (int16_t)layout->timer_banner_x[mode],
                                                (int16_t)layout->timer_banner_y[mode], 64, 16, 0, 0, 0);
    ShipHudCorners uv = {{banner->u0, banner->v0}, {banner->u1, banner->v1},
                         {banner->u2, banner->v2}, {banner->u3, banner->v3}};
    ship_hud_corners_flip(uv);
    banner->u0 = (uint8_t)uv[0][0];
    banner->v0 = (uint8_t)uv[0][1];
    banner->u1 = (uint8_t)uv[1][0];
    banner->v1 = (uint8_t)uv[1][1];
    banner->u2 = (uint8_t)uv[2][0];
    banner->v2 = (uint8_t)uv[2][1];
    banner->u3 = (uint8_t)uv[3][0];
    banner->v3 = (uint8_t)uv[3][1];
    ShipHudCorners points = {{banner->x0, banner->y0}, {banner->x1, banner->y1},
                             {banner->x2, banner->y2}, {banner->x3, banner->y3}};
    ship_hud_corners_flip(points);
    banner->x0 = points[0][0];
    banner->y0 = points[0][1];
    banner->x1 = points[1][0];
    banner->y1 = points[1][1];
    banner->x2 = points[2][0];
    banner->y2 = points[2][1];
    banner->x3 = points[3][0];
    banner->y3 = points[3][1];
    if (ship_scene_on && ctx->precise_clock && race_phase != 7)
        precise_banner(banner);
    else
        ship_overlay_ft4(banner);
    ship_renderer_link(ctx->renderer->ot, banner);
}
