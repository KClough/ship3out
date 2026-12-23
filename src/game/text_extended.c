/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "text.h"
#include "scene_overlay.h"

s32 ship_text_extended(ShipExtendedTextRenderer *ctx, s32 code, s32 x, s32 y, s32 font, s32 color, s32 mode)
{
    const Glyph *glyphs;
    const Glyph *glyph;
    s32 u;
    s32 r1, r3;
    const QuadTextureResource *tex;
    POLY_FT4 *poly;
    s32 width;
    s32 adjust;
    s32 spacing;
    const Glyph *compact = 0;
    spacing = 2;
    const bool amber = mode == SHIP_TEXT_SIDE_AMBER || mode == SHIP_TEXT_SIDE_AMBER_DARK;
    const bool tinted = mode >= SHIP_TEXT_SIDE_DISABLED && mode <= SHIP_TEXT_SIDE_MUTED;
    switch (font) {
    case 18:
        glyphs = ctx->base.fonts[0];
        if (mode == 0) {
            tex = ctx->base.textures[ctx->font18_textures[0]];
        } else if (mode == 2) {
            tex = ctx->base.textures[ctx->font18_textures[1]];
        } else if (mode == 3) {
            tex = ctx->base.textures[ctx->font18_textures[2]];
        } else if (mode == 4) {
            tex = ctx->base.textures[ctx->font18_textures[3]];
        } else if (mode == 1) {
            tex = ctx->base.textures[ctx->base.texture_base];
        } else {
            goto unsupported;
        }
        adjust = 1;
        break;
    case 8:
        if ((mode >= 6 && mode <= 9) || tinted) {
            glyphs = ctx->base.fonts[2];
            font = 9;
            tex = ctx->base.textures[ctx->side8_textures[mode == 8 || mode == 9]];
            adjust = -4;
        } else if (mode == 0x900 || mode == 0x901) {
            glyphs = ctx->font8_special;
            if (mode == 0x900) {
                tex = ctx->base.textures[ctx->base.texture_base + 20];
            } else if (mode == 0x901) {
                tex = ctx->base.textures[ctx->base.texture_base + 20];
            }
            adjust = -4;
        } else {
            glyphs = ctx->base.fonts[1];
            if (mode == 0) {
                tex = ctx->base.textures[ctx->font8_textures[0]];
            } else if (mode == 2 || mode == SHIP_TEXT_TAB) {
                tex = ctx->base.textures[ctx->font8_textures[2]];
            } else if (mode == 3) {
                tex = ctx->base.textures[ctx->font8_textures[3]];
            } else if (mode == 4) {
                tex = ctx->base.textures[ctx->font8_textures[4]];
            } else if (mode == 1 || mode == 0x200) {
                tex = ctx->base.textures[ctx->font8_textures[1]];
            } else if (mode == 5 || mode == 0x201) {
                tex = ctx->base.textures[ctx->font8_textures[5]];
            } else {
                goto unsupported;
            }
            adjust = 1;
        }
        break;
    case SHIP_TEXT_COMPACT_RU:
    case 9:
        if ((mode >= 6 && mode <= 9) || tinted) {
            glyphs = ctx->font8_side;
#ifdef SHIP_PSX
            if (code >= SHIP_RU_SIDE) glyphs = ctx->base.fonts[2];
#endif
            if (font == SHIP_TEXT_COMPACT_RU) {
                compact = &glyphs[code];
                glyphs = ctx->base.fonts[2];
            }
            font = 8;
            tex = ctx->base.textures[ctx->side9_textures[mode == 8 || mode == 9]];
            adjust = -4;
        } else {
            goto unsupported;
        }
        break;
    case 16:
        glyphs = ctx->base.fonts[3];
        tex = ctx->base.textures[ctx->font16_textures[0]];
        if (mode == 11 || mode == 0 || mode == 0x300) {
            tex = ctx->base.textures[ctx->font16_textures[1]];
        } else if (mode == 10 || mode == 0x302) {
            tex = ctx->base.textures[ctx->font16_textures[2]];
        } else if (mode == 12 || mode == 0x301) {
            tex = ctx->base.textures[ctx->font16_textures[3]];
        }
        adjust = 1;
        spacing = 2;
        break;
    default:
    /* Retail 8010eb1c/8010eb38 leave these selector values in v0. Retail
     * draws modes a font has no texture for with stale registers; no
     * retail caller passes one (only 8010ffa0 forwards a caller's mode, and
     * its sole caller 80117db4 is never called), so they draw nothing here,
     * like unknown fonts. */
    unsupported:
        return font < 10 ? 6 : 18;
    }

    /* The two spare rows sit above the baseline for Й and Ё. Draw all
     * nine rows even in the side face normally drawn eight rows tall. */
#ifdef SHIP_PSX
    if (code >= SHIP_RU_SIDE && (code == psx_fonts.side[0x8a - 128] || code == psx_fonts.side[0xcb - 128])) {
#else
    if (code == SHIP_RU_SIDE + 9 || code == SHIP_RU_SIDE + 32) {
#endif
        y = (s32)((u32)y - 2);
        font = 9;
    }
    glyph = &glyphs[code];
    width = glyph->width;
    poly = ctx->base.next;
    poly->u0 = glyph->u;
    poly->v0 = glyph->v;
    poly->u1 = glyph->u + width + 1;
    poly->v1 = glyph->v;
    poly->u2 = glyph->u;
    poly->v2 = glyph->v + font;
    poly->u3 = glyph->u + width + 1;
    poly->v3 = glyph->v + font;
    /* Narrow the screen quad, never crop the full-height outline. */
    if (compact) width = compact->width;
    poly->clut = tex->header.component_2_or_clut;
#ifdef SHIP_PSX
    /* Fitted labels and scroll marks share these slots. A previous frame
     * can leave a modulated quad or even a shorter triangle here. */
    setPolyFT4(poly);
    setShadeTex(poly, !tinted);
#else
    if (tinted) {
        if ((poly->pad2 & ~1u) != SHIP_TEXT_TINT_MARK) poly->pad2 = SHIP_TEXT_TINT_MARK | (poly->code & 1);
        setShadeTex(poly, 0);
    } else if ((poly->pad2 & ~1u) == SHIP_TEXT_TINT_MARK) {
        setShadeTex(poly, poly->pad2 & 1);
        poly->pad2 = 0;
    }
#endif

    if (mode == 6 || mode == 7 || mode == 0x900 || tinted) {
        if (mode == 0x900) {
            setSemiTrans(poly, 1);
        } else {
            setSemiTrans(poly, 0);
        }
        spacing = 1;
        poly->tpage = getTPage(0, 1, tex->pixel_x, tex->pixel_y);
        poly->r0 = poly->g0 = poly->b0 = mode == SHIP_TEXT_SIDE_DISABLED ? 0x27 : mode == SHIP_TEXT_SIDE_MUTED ? 0x50 : 0x7f;
        if (amber) {
            const bool dark = mode == SHIP_TEXT_SIDE_AMBER_DARK;
            poly->r0 = dark ? 0x36 : 0xa8;
            poly->g0 = dark ? 0x20 : 0x88;
            poly->b0 = dark ? 0x08 : 0x36;
        }
    } else if (mode == 0x300 || mode == 0x301) {
        setSemiTrans(poly, 1);
        width *= 2;
        poly->tpage = getTPage(0, 1, tex->pixel_x, tex->pixel_y);
        poly->r0 = 0;
        poly->g0 = 0;
        poly->b0 = 0;
    } else if (mode == 8 || mode == 9 || mode == 0x901) {
        setSemiTrans(poly, 1);
        spacing = 1;
        poly->tpage = getTPage(0, 2, tex->pixel_x, tex->pixel_y);
        poly->r0 = 0x1f;
        poly->g0 = 0x1f;
        poly->b0 = 0x1f;
    } else if (mode == 0x302) {
        setSemiTrans(poly, 1);
        width *= 2;
        poly->tpage = getTPage(0, 1, tex->pixel_x, tex->pixel_y);
        poly->r0 = color;
        poly->g0 = color;
        poly->b0 = color;
    } else if (mode == 0x200) {
        setSemiTrans(poly, 1);
        width *= 2;
        poly->tpage = getTPage(0, 1, tex->pixel_x, tex->pixel_y);
    } else if (mode == 0x201) {
        setSemiTrans(poly, 1);
        width *= 2;
        poly->tpage = getTPage(0, 1, tex->pixel_x, tex->pixel_y);
        poly->r0 = color;
        poly->g0 = color;
        poly->b0 = color;
    } else if (mode == 3 && font == 18) {
        setSemiTrans(poly, 1);
        width *= 2;
        poly->tpage = getTPage(0, 1, tex->pixel_x, tex->pixel_y);
    } else {
        setSemiTrans(poly, 0);
        if (mode == SHIP_TEXT_TAB) spacing = 1;
        else width *= 2;
        poly->tpage = getTPage(0, 0, tex->pixel_x, tex->pixel_y);
    }

    r3 = x - adjust;
    r1 = x + width;
    r1 = r1 + 1 - adjust;
    poly->x1 = poly->x3 = r1;
    poly->x0 = poly->x2 = r3;
    poly->y0 = poly->y1 = y;
    poly->y2 = poly->y3 = y + font;
    ship_overlay_link_ft4(ctx->base.head, poly);
    u = width + spacing;
    x += u;
    ctx->base.next++;
    return x;
}

int32_t ship_text_side_clip(ShipExtendedTextRenderer *ctx, int32_t code, int32_t x, int32_t y,
                           int32_t shade, int32_t mode, int32_t left, int32_t right)
{
    const Glyph *glyphs = mode == 0x900 || mode == 0x901 ? ctx->font8_special : ctx->base.fonts[2];
    const int advance = glyphs[code].width + 1;
    const int first = x + 4, last = first + advance;
    if (left < right && last > left && first < right) {
        POLY_FT4 *poly = ctx->base.next;
        ship_text_extended(ctx, code, x, y, 8, shade, mode);
        if (first < left) {
            poly->x0 = poly->x2 = left;
            poly->u0 = poly->u2 += left - first;
        }
        if (last > right) {
            poly->x1 = poly->x3 = right;
            poly->u1 = poly->u3 -= last - right;
        }
    }
    return x + advance;
}
