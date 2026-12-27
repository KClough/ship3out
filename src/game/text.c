/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "text.h"
#include "scene_overlay.h"
#include "frame.h"
#include "wipe/gpu.h"
#include <assert.h>
#include <string.h>

_Static_assert((int)SHIP_PAUSE_TEXT_SELECTED == LINK_MENU_SELECTED && (int)SHIP_PAUSE_TEXT_DISABLED == LINK_MENU_MUTED,
               "pause text styles index the menu palette");

/* The machine records text synchronously. While a live numeric group owns
 * the scene slot, its regular glyphs only go to the classic ordering table. */
static bool hide_scene_glyphs;
static unsigned classic_digit_index, classic_extra_digits;

static const Glyph *glyph_font(const ShipTextRenderer *ctx, int32_t mode, int32_t *height)
{
    static const int32_t heights[] = {18, 8, 9, 16};
    const unsigned font = mode < 6 || mode >= 20 ? 0 : mode < 12 ? 1 : mode < 14 ? 2 : 3;
    *height = heights[font];
    return ctx->fonts[font];
}

static ShipTextMaterial glyph_material(const ShipTextRenderer *ctx, int32_t mode)
{
    const QuadTextureResource *tex = ctx->textures[ctx->texture_base + mode - 1];
    const bool semi = mode == 3 || mode == 9 || mode == 17;
    return (ShipTextMaterial){getTPage(0, semi, tex->pixel_x, tex->pixel_y),
                              getClut(tex->palette_x, tex->palette_y), semi};
}

void ship_text_scene_glyph(const Glyph *glyph, int rows, int x, int y, int width, int height,
                           ShipTextMaterial material, unsigned space, CVECTOR color)
{
    const uint8_t u = glyph->u, right = glyph->u + glyph->width + 1;
    const uint16_t v = (uint8_t)glyph->v << 8, bottom = (uint8_t)(glyph->v + rows) << 8;
    SceneOverlay draw = {.corners = 4, .space = space,
        .flags = SCENE_DRAW_TEXTURED | (material.semi ? SCENE_DRAW_SEMI : 0),
        .tpage = material.tpage, .clut = material.clut,
        .xy = {{x, y}, {x + width, y}, {x, y + height}, {x + width, y + height}},
        .uv = {u | v, right | v, u | bottom, right | bottom}};
    ship_overlay_color(&draw, color);
    ship_scene_overlay(&draw, NULL);
}

#if !defined(SHIP_PSX) && !defined(SHIP_DS)
static void menu_shape(const ShipTextRenderer *ctx, LinkMenuShape *shape, const Glyph *g)
{
    if (!shape->width) {
        const ShipTextMaterial material = glyph_material(ctx, 15);
        shape->width = g->width + 1;
        for (unsigned row = 0; row < LINK_MENU_ROWS; ++row)
            shape->row[row] = gpu_glyph_row(material.tpage, material.clut, g->u, g->v + row, shape->width);
    }
}

void ship_text_menu_alphabet(const ShipTextRenderer *ctx)
{
    LinkMenu *menu = &ship_frame_current->menu_pending.menu;
    for (unsigned i = 0; i < LINK_MENU_LETTERS; ++i)
        menu_shape(ctx, &menu->shapes[i], &ctx->fonts[3][i]);
}

static void menu_glyph(const ShipTextRenderer *ctx, unsigned code, const Glyph *g,
                       int x, int y, int width, int height, unsigned style)
{
    ShipFrame *frame = ship_frame_current;
    LinkMenu *menu = &frame->menu_pending.menu;
    menu_shape(ctx, &menu->shapes[code], g);
    assert(frame->menu_pending.count < LINK_MENU_GLYPHS);
    menu->glyphs[frame->menu_pending.count++] = (LinkMenuGlyph){x, y, width, height, code, style};
}
#endif

static POLY_FT4 *glyph_packet(ShipTextRenderer *ctx, const Glyph *glyph, int rows, uint8_t shade,
                              ShipTextMaterial material)
{
    POLY_FT4 *poly = ctx->next++;
    setlen(poly, 9);
    poly->code = 0x2c | (material.semi ? 2 : 0);
    poly->tpage = material.tpage;
    poly->clut = material.clut;
    setUVWH(poly, glyph->u, glyph->v, glyph->width + 1, rows);
    poly->r0 = poly->g0 = poly->b0 = shade;
#ifndef SHIP_PSX
    if ((poly->pad2 & ~1u) == SHIP_TEXT_TINT_MARK) poly->pad2 = 0;
#endif
    return poly;
}

#if defined(SHIP_PSX) || defined(SHIP_DS)
/* There is no host compositor. Scale the atlas quad in the ordering table. */
static void menu_glyph(ShipTextRenderer *ctx, unsigned code, const Glyph *g,
                       int x, int y, int width, int height, unsigned style)
{
    const bool muted = style == LINK_MENU_MUTED || style == LINK_MENU_FRONT_MUTED;
    const int mode = style == LINK_MENU_SELECTED || style == LINK_MENU_FRONT_SELECTED ? 16 : 15;
    POLY_FT4 *p = glyph_packet(ctx, g, 16, muted ? 0x58 : 0x80, glyph_material(ctx, mode));
    setXYWH(p, x, y, width, height);
    ship_renderer_link(ctx->head, p);
}
#endif

static s32 glyph_draw(ShipTextRenderer *ctx, s32 code, s32 x, s32 y, s32 mode, bool compact, uint8_t shade)
{
    int32_t rows;
    const Glyph *glyph = &glyph_font(ctx, mode, &rows)[code];
    const ShipTextMaterial material = glyph_material(ctx, mode);
    const s32 width = glyph->width * 2;
    const s32 left = x - !compact;
    const s32 span = compact ? ((width + 1) * 5 + 4) / 8 : width + 1;
    const s32 height = compact ? 10 : rows;
    const s32 next = x + (compact ? ((width + 2) * 5 + 4) / 8 : width + 2);
    if (ship_scene_on && (compact || !hide_scene_glyphs))
        ship_text_scene_glyph(glyph, rows, left, y, span, height, material,
                              compact ? SCENE_OVERLAY_FILTERED : 0, (CVECTOR){shade, shade, shade, 0});
    if (SHIP_SCENE_AVAILABLE && ctx->hud_scene_only) return next;

    POLY_FT4 *poly = glyph_packet(ctx, glyph, rows, shade, material);
    setXYWH(poly, left, y, span, height);
    if (!compact && hide_scene_glyphs && ship_scene_classic_live) {
        if (classic_extra_digits) {
            ship_scene_classic_digits(poly, classic_digit_index, classic_extra_digits);
            classic_extra_digits = 0;
        } else {
            ship_scene_classic_patch(poly, SCENE_PATCH_DIGIT, classic_digit_index);
        }
        ++classic_digit_index;
    }
    ship_renderer_link(ctx->head, poly);
    return next;
}

s32 ship_text_glyph(ShipTextRenderer *ctx, s32 code, s32 x, s32 y, s32 mode)
{
    return glyph_draw(ctx, code, x, y, mode, false, 0x80);
}

void ship_text_hud_digits(const ShipTextRenderer *ctx, uint8_t source, uint8_t format,
                         uint32_t value, int32_t x, int32_t y, int32_t mode)
{
    int32_t height;
    const Glyph *font = glyph_font(ctx, mode, &height);
    const ShipTextMaterial material = glyph_material(ctx, mode);
    SceneHudDigits digits = { .value = value, .x = x, .y = y, .tpage = material.tpage, .clut = material.clut,
        .height = height, .source = source, .format = format,
        .flags = SCENE_DRAW_TEXTURED | (material.semi ? SCENE_DRAW_SEMI : 0) };
    for (unsigned d = 0; d < 12; d++) {
        const Glyph *g = &font[d < 10 ? 26 + d : 0x24 + d - 10];
        digits.glyph[d][0] = g->u;
        digits.glyph[d][1] = g->v;
        digits.glyph[d][2] = g->width;
    }
    ship_scene_hud_digits(&digits);
    hide_scene_glyphs = true;
    if (ship_scene_classic_live) {
        classic_digit_index = (ship_scene_overlay_count() - 1) * SCENE_HUD_DIGIT_LIMIT;
        /* Retail speed has at least three whole digits, at most five.
         * Reserve carries in Classic's copy only; never grow the game OT. */
        classic_extra_digits = format == SCENE_HUD_DECIMAL ?
            (value < 100000u) + (value < 1000000u) : 0;
    }
}

void ship_text_hud_end(void)
{
    hide_scene_glyphs = false;
}

void ship_text_pause_small(ShipTextRenderer *ctx, const uint8_t *text, int32_t x, int32_t y, ShipPauseTextStyle style)
{
    int32_t code = 0;
    for (uint8_t c; (c = *text++);) {
        if (c == ' ') {
            x += 5;
            continue;
        }
        code = ship_text_code(c, code, 0);
        x = glyph_draw(ctx, code, x, y, style == SHIP_PAUSE_TEXT_SELECTED ? 18 : 15, true,
                       style == SHIP_PAUSE_TEXT_DISABLED ? 0x58 : 0x80);
    }
}

enum { PAUSE_FONT_HEIGHT = 16, VALUE_GAP = 14 };

int ship_text_face_button(const char *label)
{
    static const char *const names[] = {"TRIANGLE", "CROSS", "SQUARE", "CIRCLE"};
    for (unsigned i = 0; i < sizeof names / sizeof *names; ++i)
        if (!strcmp(label, names[i])) return (int)i;
    return -1;
}

/* Round each glyph's advance independently so it has the same shape wherever
 * it appears. The retail pause font stores two screen pixels per atlas column.
 * `style` is a LINK_MENU_* palette entry, or negative to only measure. */
static int fitted_string(ShipTextRenderer *ctx, ShipExtendedTextRenderer *icons,
                         const char *s, int height, int x, int y, int style, const int clip[2])
{
    const Glyph *font = ctx->fonts[3];
    const int start = x;
    for (; s && *s; ++s) {
        const unsigned char token = (unsigned char)*s;
        if (icons && token >= 1 && token <= 4) {
            const int code = 0x44 + token - 1;
            if (style >= 0 && (!clip || (x >= clip[0] && x + icons->base.fonts[2][code].width + 2 <= clip[1]))) {
                const int mode = style == LINK_MENU_SELECTED ? SHIP_TEXT_SIDE_AMBER :
                                 style == LINK_MENU_FRONT_NORMAL ? 8 : 7;
                ship_text_extended(icons, code, x, y + (height - 9) / 2, 8, 0x81, mode);
            }
            x += icons->base.fonts[2][code].width + 2;
            continue;
        }
        unsigned char c = *s >= 'a' && *s <= 'z' ? *s - ('a' - 'A') : *s;
        /* Parentheses take the brackets; a character with no glyph draws '_'. */
        if (c == '(') c = '[';
        else if (c == ')') c = ']';
        else if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr(" :./+-%[]_=?", c))
                 && ship_russian_letter(c) < 0) c = '_';
        int advance = 8;
        if (c != ' ') {
            const unsigned code = ship_text_code(c, 0x30, 0);
            const Glyph *g = &font[code];
            advance = 2 * (g->width + 1);
            const int width = ((advance - 1) * height + PAUSE_FONT_HEIGHT / 2) / PAUSE_FONT_HEIGHT;
            if (style >= 0 && width && (!clip || (x >= clip[0] && x + width <= clip[1])))
                menu_glyph(ctx, code, g, x, y, width, height, (unsigned)style);
        }
        x += (advance * height + PAUSE_FONT_HEIGHT / 2) / PAUSE_FONT_HEIGHT;
    }
    return x - start;
}

void ship_text_fit_pause_label(ShipTextRenderer *ctx, const char *label, int x, int y, int right,
                              ShipPauseTextStyle style)
{
    int height = 10;
    while (height && fitted_string(ctx, NULL, label, height, 0, 0, -1, NULL) > right - x) --height;
    if (height) fitted_string(ctx, NULL, label, height, x, y, (int)style, NULL);
}

int ship_text_pause_width(ShipTextRenderer *ctx, const char *label, int height)
{
    return fitted_string(ctx, NULL, label, height, 0, 0, -1, NULL);
}

void ship_text_pause_clip(ShipTextRenderer *ctx, const char *label, int x, int y, int right, int height,
                          ShipPauseTextStyle style, bool frontend, int offset)
{
    fitted_string(ctx, NULL, label, height, x - offset, y, (int)style + (frontend ? LINK_MENU_FRONT_NORMAL : 0),
                  (const int[]){x, right});
}

void ship_text_pause_marquee(ShipTextRenderer *ctx, const char *label, int x, int y, int right,
                             ShipPauseTextStyle style, unsigned fields)
{
    const int height = 10;
    ship_text_pause_clip(ctx, label, x, y, right, height, style, false, fields <= 60 ? 0 :
        ship_text_marquee_offset(ship_text_pause_width(ctx, label, height) - (right - x), fields));
}

/* Reserve the last two shapes for the down and up scroll marks. */
enum { MARK_SHAPE_DOWN = LINK_MENU_SHAPES - 2, MARK_SHAPE_UP, MARK_WIDTH = 19, MARK_TOP = 3, MARK_ROWS = 10 };
_Static_assert(SHIP_RU_FIRST + SHIP_RU_LETTERS <= MARK_SHAPE_DOWN, "menu glyphs overlap scroll marks");
static int mark_width(int height)
{
    return (height * MARK_WIDTH + LINK_MENU_ROWS / 2) / LINK_MENU_ROWS;
}

static void scroll_mark(ShipTextRenderer *ctx, int x, int y, int height, bool down, unsigned style)
{
#if defined(SHIP_PSX) || defined(SHIP_DS)
    POLY_F3 *p = (POLY_F3 *)ctx->next++;
    const int top = y + height * MARK_TOP / LINK_MENU_ROWS;
    const int bottom = y + height * (MARK_TOP + MARK_ROWS) / LINK_MENU_ROWS;
    const int base = down ? top : bottom;
    const int width = mark_width(height);
    setPolyF3(p);
    setRGB0(p, 0x58, 0x58, 0x58);
    setXY3(p, x, base, x + width, base, x + width / 2, down ? bottom : top);
    ship_renderer_link(ctx->head, p);
#else
    (void)ctx;
    ShipFrame *frame = ship_frame_current;
    LinkMenu *menu = &frame->menu_pending.menu;
    const unsigned code = down ? MARK_SHAPE_DOWN : MARK_SHAPE_UP;
    LinkMenuShape *shape = &menu->shapes[code];
    if (!shape->width) {
        shape->width = MARK_WIDTH;
        for (unsigned i = 0; i < MARK_ROWS; ++i) {
            const unsigned inset = down ? i : MARK_ROWS - 1 - i;
            shape->row[MARK_TOP + i] = ((1u << (MARK_WIDTH - 2 * inset)) - 1) << inset;
        }
    }
    assert(frame->menu_pending.count < LINK_MENU_GLYPHS);
    menu->glyphs[frame->menu_pending.count++] = (LinkMenuGlyph){x, y, mark_width(height), height, code, style};
#endif
}

void ship_text_fit_rows(ShipTextRenderer *ctx, ShipExtendedTextRenderer *icons, const ShipTextRow *rows, unsigned count,
                        const unsigned *scroll, unsigned first, unsigned window, int x, int y, int right, int bottom, bool frontend)
{
    if (!count || !window || first >= count || right <= x || bottom <= y) return;
    const int stride = (bottom - y) / (int)window;
    const bool scrolls = count > window;
    int label_width = 0;
    int height = stride < PAUSE_FONT_HEIGHT ? stride : PAUSE_FONT_HEIGHT;
    for (; height > 0; --height) {
        label_width = 0;
        int value_width = 0;
        for (unsigned i = 0; i < count; ++i) {
            const int label = fitted_string(ctx, NULL, rows[i].label, height, 0, 0, -1, NULL);
            const int value = scroll ? 0 : fitted_string(ctx, icons, rows[i].value, height, 0, 0, -1, NULL);
            if (label > label_width) label_width = label;
            if (value > value_width) value_width = value;
        }
        /* A scrolling list keeps a column at the right for its marks. */
        const int marks = scrolls ? VALUE_GAP + mark_width(height) : 0;
        if (label_width + VALUE_GAP + value_width + marks <= right - x) break;
    }
    if (!height) return;
    const unsigned end = count - first < window ? count : first + window;
    for (unsigned i = first; i < end; ++i) {
        const int top = y + (int)(i - first) * stride;
        const int style = (rows[i].selected ? LINK_MENU_SELECTED : LINK_MENU_NORMAL) + (frontend ? LINK_MENU_FRONT_NORMAL : 0);
        fitted_string(ctx, NULL, rows[i].label, height, x, top, style, NULL);
        const int column[2] = {x + label_width + VALUE_GAP, right - (scrolls ? VALUE_GAP + mark_width(height) : 0)};
        const int offset = scroll && rows[i].selected && *scroll > 60 ? ship_text_marquee_offset(
            fitted_string(ctx, icons, rows[i].value, height, 0, 0, -1, NULL) - (column[1] - column[0]), *scroll) : 0;
        fitted_string(ctx, icons, rows[i].value, height, column[0] - offset, top, style, scroll ? column : NULL);
    }
    const unsigned muted = LINK_MENU_MUTED + (frontend ? LINK_MENU_FRONT_NORMAL : 0);
    const int mark_x = right - mark_width(height);
    if (first) scroll_mark(ctx, mark_x, y, height, false, muted);
    if (end < count) scroll_mark(ctx, mark_x, y + (int)(window - 1) * stride, height, true, muted);
}
