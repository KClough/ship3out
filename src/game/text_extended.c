/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "text.h"
#include "scene_overlay.h"

s32 ship_text_extended(ShipExtendedTextRenderer *ctx, s32 code, s32 x, s32 y, s32 font, s32 color, s32 mode)
{
    const Glyph *glyphs;
    const QuadTextureResource *tex;
    s32 adjust;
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
    case 9:
        if ((mode >= 6 && mode <= 9) || tinted) {
            glyphs = ctx->font8_side;
#ifdef SHIP_PSX
            if (code >= SHIP_RU_SIDE) glyphs = ctx->base.fonts[2];
#endif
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
    const Glyph *glyph = &glyphs[code];
    int width = glyph->width, spacing = 1;
    unsigned blend = 1;
    bool semi = true, set_color = true;
    CVECTOR rgb;
    if (mode == 6 || mode == 7 || mode == 0x900 || tinted) {
        semi = mode == 0x900;
        if (amber) {
            const bool dark = mode == SHIP_TEXT_SIDE_AMBER_DARK;
            rgb = dark ? (CVECTOR){0x36, 0x20, 0x08, 0} : (CVECTOR){0xa8, 0x88, 0x36, 0};
        } else {
            const uint8_t shade = mode == SHIP_TEXT_SIDE_DISABLED ? 0x27 : mode == SHIP_TEXT_SIDE_MUTED ? 0x50 : 0x7f;
            rgb = (CVECTOR){shade, shade, shade, 0};
        }
    } else if (mode == 8 || mode == 9 || mode == 0x901) {
        blend = 2;
        rgb = (CVECTOR){0x1f, 0x1f, 0x1f, 0};
    } else {
        if (mode != SHIP_TEXT_TAB) {
            width *= 2;
            spacing = 2;
        }
        if (mode == 0x300 || mode == 0x301) {
            rgb = (CVECTOR){0};
        } else if (mode == 0x302 || mode == 0x201) {
            rgb = (CVECTOR){color, color, color, 0};
        } else {
            semi = mode == 0x200 || (mode == 3 && font == 18);
            blend = semi;
            set_color = false;
        }
    }

    const ShipTextMaterial material = {getTPage(0, blend, tex->pixel_x, tex->pixel_y),
                                       tex->header.component_2_or_clut, semi};
    const int left = x - adjust, next = x + width + spacing;
    if (SHIP_SCENE_AVAILABLE && ctx->base.hud_scene_only) {
        /* The indexed font pool starts raw white. The demo tag takes the
         * side face's 0x7f shade, not the string's supplied color. */
        if (!set_color) rgb = (CVECTOR){255, 255, 255, 0};
        ship_text_scene_glyph(glyph, font, left, y, width + 1, font, material,
                              tinted ? 0 : SCENE_OVERLAY_RAW, rgb);
        return next;
    }

    POLY_FT4 *poly = ctx->base.next++;
    setUVWH(poly, glyph->u, glyph->v, glyph->width + 1, font);
    setXYWH(poly, left, y, width + 1, font);
    poly->clut = material.clut;
    poly->tpage = material.tpage;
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
    setSemiTrans(poly, semi);
    if (set_color) setRGB0(poly, rgb.r, rgb.g, rgb.b);
    ship_overlay_link_ft4(ctx->base.head, poly);
    return next;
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
