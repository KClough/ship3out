/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_canvas.h"
#include "hud_corners.h"
#include "effects.h"
#include "scene_overlay.h"
#include "ship_abort.h"

/* R can skip the compatibility stream only when there is no other consumer.
 * Retained feedback pages, glow, checkpoints and Classic all need the OT. */
static bool scene_only(const ShipRenderer *renderer)
{
    return SHIP_SCENE_AVAILABLE && renderer->scratch_only && !ship_scene_classic && ship_scene_replaces_world();
}

void hud_blend(ShipHudWidgets *ctx, unsigned style)
{
    if (!scene_only(ctx->renderer))
        ship_effect_drawmode(ctx->renderer, ctx->dither, style == HUD_ADD, 0);
}

void hud_solid(ShipRenderer *renderer, const int16_t xy[4][2], uint8_t r, uint8_t g, uint8_t b)
{
    const CVECTOR color = {r, g, b, 0};
    if (!scene_only(renderer))
        ship_renderer_link(renderer->ot, ship_effect_flat_quad(renderer, xy, color, false));
    ship_overlay_flat(xy, color, 0, false);
}

/* The one-pixel gauge ticks are present only in the retail artwork. */
void hud_dot(ShipHudWidgets *ctx, unsigned row, uint8_t r, uint8_t g, uint8_t b)
{
    if (scene_only(ctx->renderer)) return;
    int16_t x = ctx->layout->dot_x[row][ctx->mode], y = ctx->layout->dot_y[row][ctx->mode];
    const int16_t xy[4][2] = {{x, y}, {x + 2, y}, {x, y + 1}, {x + 2, y + 1}};
    ship_renderer_link(ctx->renderer->ot, ship_effect_flat_quad(ctx->renderer, xy, (CVECTOR){r, g, b, 0}, true));
}

ShipTextRenderer *hud_text_begin(ShipHudWidgets *ctx)
{
    ShipTextRenderer *text = ctx->text;
    text->hud_scene_only = scene_only(ctx->renderer);
    text->next = (void *)ctx->renderer->packets;
    text->head = ctx->renderer->ot;
    return text;
}

void hud_text_end(ShipHudWidgets *ctx)
{
    ctx->renderer->packets = (void *)ctx->text->next;
    ctx->text->hud_scene_only = false;
}

/* One semantic group drives all interpolated pictures. Only a compatibility
 * consumer needs the individual glyphs for the current simulation sample. */
void hud_digits(ShipHudWidgets *ctx, unsigned source, unsigned format, int value, int x, int y, int font)
{
    ShipTextRenderer *text = ctx->text;
    if (ship_scene_on) ship_text_hud_digits(text, source, format, value, x, y, font);
    if (!text->hud_scene_only) {
        switch (format) {
        case SCENE_HUD_TIME:
            ship_text_race_time(text, value, x, y, 1, -1, ctx->screen_mode);
            break;
        case SCENE_HUD_FRACTION:
            if (source == SCENE_HUD_CHECK_CLOCK)
                ship_text_signed(text, value % 100, x, y, font, 2, ctx->screen_mode);
            else {
                x = ship_text_glyph(text, 26 + value % 100 / 10, x, y, font);
                ship_text_glyph(text, 26 + value % 10, x, y, font);
            }
            break;
        case SCENE_HUD_DECIMAL:
            ship_text_number(text, value / 100, value % 100, x, y, font, 3);
            break;
        case SCENE_HUD_LAP:
            ship_text_race_time(text, value, x, y, font, font, ctx->screen_mode);
            break;
        }
    }
    if (ship_scene_on) ship_text_hud_end();
}

void hud_label(ShipHudWidgets *ctx, const uint8_t *label, int x, int y, int font)
{
    ship_text_string(hud_text_begin(ctx), label, x, y, font, ctx->screen_mode, ctx->font_override);
    hud_text_end(ctx);
}

void hud_demo_label(ShipHudWidgets *ctx, ShipExtendedTextRenderer *extended, int shade)
{
    extended->base.head = ctx->renderer->ot;
    extended->base.hud_scene_only = scene_only(ctx->renderer);
    ship_text_extended_string(extended, (const uint8_t *)ctx->layout->demo_tag, 28, 190, 8, 7, shade);
    extended->base.hud_scene_only = false;
}

static uint16_t uv(int u, int v)
{
    return (uint8_t)u | (uint16_t)(uint8_t)v << 8;
}

static void image_uv(uint16_t out[4], HudImage *image, int right, int bottom)
{
    out[0] = uv(image->u_top_left[0], image->v_top_left[0]);
    out[1] = uv(image->u_top_right[0] + right, image->v_top_right[0]);
    out[2] = uv(image->u_bottom_left[0], image->v_bottom_left[0] + bottom);
    out[3] = uv(image->u_bottom_right[0] + right, image->v_bottom_right[0] + bottom);
}

static SceneOverlay sprite(HudImage *image, int x, int y, int w, int h, unsigned style, uint8_t shade)
{
    SceneOverlay draw = {.corners = 4, .flags = SCENE_DRAW_TEXTURED,
        .xy = {{x, y}, {x + w, y}, {x, y + h}, {x + w, y + h}},
        .tpage = getTPage(0, !!(style & HUD_ADD), image->pixel_x, image->pixel_y),
        .clut = image->header.component_2_or_clut};
    if (style & (HUD_HALF | HUD_ADD)) draw.flags |= SCENE_DRAW_SEMI;
    ship_overlay_color(&draw, (CVECTOR){shade, shade, shade, 0});
    return draw;
}

static void packet_uv(POLY_FT4 *p, const uint16_t coords[4])
{
    p->u0 = coords[0]; p->v0 = coords[0] >> 8;
    p->u1 = coords[1]; p->v1 = coords[1] >> 8;
    p->u2 = coords[2]; p->v2 = coords[2] >> 8;
    p->u3 = coords[3]; p->v3 = coords[3] >> 8;
}

static void packet_image(POLY_FT4 *p, const SceneOverlay *draw)
{
    p->tpage = draw->tpage;
    p->clut = draw->clut;
    packet_uv(p, draw->uv);
    setXY4(p, draw->xy[0][0], draw->xy[0][1], draw->xy[1][0], draw->xy[1][1],
              draw->xy[2][0], draw->xy[2][1], draw->xy[3][0], draw->xy[3][1]);
}

static void submit(ShipHudWidgets *ctx, const SceneOverlay *draw, bool record)
{
    if (ship_scene_on && record) ship_scene_overlay(draw, NULL);
    if (scene_only(ctx->renderer)) return;
    POLY_FT4 *p = (void *)ctx->renderer->packets;
    ctx->renderer->packets += sizeof *p;
    setPolyFT4(p);
    setSemiTrans(p, draw->flags & SCENE_DRAW_SEMI);
    p->r0 = p->g0 = p->b0 = draw->color[0][0];
    packet_image(p, draw);
    if (ship_scene_classic_live && (draw->space & SCENE_OVERLAY_GAUGE))
        ship_scene_classic_patch(p, SCENE_PATCH_GAUGE, ship_scene_overlay_count() - 1);
    ship_renderer_link(ctx->renderer->ot, p);
}

/* Repeat the second transparent window for milliseconds without moving the
 * panel edges. The compatibility stream still gets the unsliced banner. */
static void clock_windows(SceneOverlay draw)
{
    static const int16_t slices[][3] = {{0, 0, 24}, {24, 12, 12}, {36, 36, 28}};
    const uint8_t start = draw.uv[0], span = draw.uv[1] - start;
    const int origin = draw.xy[0][0];
    for (unsigned i = 0; i < 3; ++i) {
        const int x = slices[i][0], u = slices[i][1], width = slices[i][2];
        for (unsigned k = 0; k < 4; ++k) {
            const int offset = (k & 1) ? width : 0;
            draw.xy[k][0] = origin + x + offset;
            draw.uv[k] = uv(start + (u + offset) * span / 64, draw.uv[k] >> 8);
        }
        ship_scene_overlay(&draw, NULL);
    }
}

void hud_sprite(ShipHudWidgets *ctx, HudImage *image, int x, int y, int width, int height, unsigned style)
{
    SceneOverlay draw = sprite(image, x, y, width, height, style, 128);
    if (style & HUD_SWATCH) {
        for (unsigned k = 0; k < 4; ++k)
            draw.uv[k] = uv(image->u_top_left[0] + (k & 1), image->v_top_left[0] + (k >> 1));
    } else {
        image_uv(draw.uv, image, !(style & HUD_SPLIT_BORDER), 1);
    }
    if (style & HUD_BOTTOM_UP) {
        ship_hud_corners_flip(draw.xy);
        for (unsigned k = 0; k < 2; ++k) {
            const uint16_t top = draw.uv[k], bottom = draw.uv[k + 2];
            draw.uv[k] = uv(top, bottom >> 8);
            draw.uv[k + 2] = uv(bottom, top >> 8);
        }
    }
    if ((style & HUD_PICKUP) && !scene_only(ctx->renderer)) {
        /* The buffered narrow variant is refreshed but never linked. */
        uint16_t narrow[4];
        image_uv(narrow, image, -8, 0);
        packet_uv(&ctx->resources->quads->pickup_narrow_quads[ctx->buffer], narrow);
    }
    if (ship_scene_on && (style & HUD_CLOCK_WINDOWS)) clock_windows(draw);
    submit(ctx, &draw, !(style & (HUD_BACKING_ONLY | HUD_CLOCK_WINDOWS)));
}

void hud_gauge(ShipHudWidgets *ctx, HudImage *image, int x, int y, int length, int height, int fill, unsigned index)
{
    SceneOverlay draw = sprite(image, x, y, fill, height, HUD_HALF, 128);
    draw.space = SCENE_OVERLAY_GAUGE;
    draw.gauge.index = index;
    draw.gauge.width = length;
    draw.gauge.original = fill;
    for (unsigned k = 0; k < 4; ++k)
        draw.uv[k] = uv(image->u_top_left[0] + (k & 1), image->v_top_left[0] + (k >> 1));
    submit(ctx, &draw, true);
    /* Only the fill's right edge moves. The cap translates as a unit. */
    draw.gauge.index += SCENE_GAUGES;
    for (unsigned k = 0; k < 4; ++k) {
        draw.xy[k][0] = x + fill + (k & 1) * 16;
        draw.xy[k][1] = y + (k >> 1) * 8;
    }
    image_uv(draw.uv, image, 1, 1);
    submit(ctx, &draw, true);
}

void hud_status(ShipHudWidgets *ctx, const HudStatusIcon *icon)
{
    SceneOverlay draw = sprite(icon->image, icon->x, icon->y, icon->width, icon->height, HUD_ADD, icon->shade);
    const int right = ctx->screen_mode ? -8 : 0;
    image_uv(draw.uv, icon->image, right, 0);
    if (ship_scene_on && icon->pulse) {
        const uint8_t shade = icon->next_shade;
        ship_overlay_ramp(&draw, &(CVECTOR){shade, shade, shade, 0});
    } else if (ship_scene_on && icon->next_image) {
        HudImage *next = icon->next_image;
        uint16_t target[4];
        image_uv(target, next, right, 0);
        const uint8_t du = target[0] - draw.uv[0], dv = (target[0] >> 8) - (draw.uv[0] >> 8);
        bool translated = true;
        for (unsigned k = 1; k < 4; ++k)
            if (target[k] != uv(draw.uv[k] + du, (draw.uv[k] >> 8) + dv)) translated = false;
        if (translated) {
            draw.flags |= SCENE_DRAW_FADE;
            draw.fade.tpage = getTPage(0, 1, next->pixel_x, next->pixel_y);
            draw.fade.clut = next->header.component_2_or_clut;
            draw.fade.uv_shift = uv(du, dv);
            draw.fade_time.age = icon->age;
            draw.fade_time.span = icon->span;
        }
    }
    submit(ctx, &draw, true);
}

void hud_direction(ShipHudWidgets *ctx, HudImage *image, int x, int y, unsigned transform, bool rival, bool lit, bool show)
{
    if ((unsigned)ctx->buffer >= 3) abort();
    /* A disappearing rival updates its image once without changing its tint.
     * A hidden route warning does the converse. Neither submits a draw. */
    POLY_FT4 *p = NULL;
    const uint8_t shade = lit ? ctx->shade : 0;
    if (!scene_only(ctx->renderer)) {
        ShipHudQuads *pool = ctx->resources->quads;
        p = rival ? &pool->rival_arrow_quads[ctx->buffer] : &pool->route_icon_quads[ctx->buffer];
        if (!rival || lit) {
            p->r0 = p->g0 = p->b0 = shade;
            setSemiTrans(p, !lit);
        }
    }
    if (!image || (!show && !p)) return;
    SceneOverlay draw = sprite(image, x, y, 32, 15, lit ? HUD_OPAQUE : HUD_HALF, shade);
    ShipHudCorners corners;
    ship_hud_corners_load(image, corners);
    if (transform & HUD_MIRROR) ship_hud_corners_mirror(corners);
    if (transform & HUD_TURN) ship_hud_corners_rotate(corners);
    if (transform & HUD_TURN_BACK) ship_hud_corners_rotate_back(corners);
    for (unsigned k = 0; k < 4; ++k) draw.uv[k] = uv(corners[k][0], corners[k][1]);
    if (p) {
        packet_image(p, &draw);
        if (show) ship_renderer_link(ctx->renderer->ot, p);
    }
    if (ship_scene_on && show) ship_scene_overlay(&draw, NULL);
}
