/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
#include "scene_overlay.h"
int32_t ship_text_semi(ShipTextRenderer *ctx, int32_t code, int32_t x, int32_t y, int32_t mode,
                       int32_t color)
{
    const Glyph *font = ctx->fonts[0];
    int32_t height = 18;
    if (mode < 6) {
    } else if (mode < 12) {
        font = ctx->fonts[1];
        height = 8;
    } else if (mode < 14) {
        font = ctx->fonts[2];
        height = 9;
    } else if (mode < 20) {
        font = ctx->fonts[3];
        height = 16;
    }
    const Glyph *glyph = &font[code];
    const QuadTextureResource *texture = ctx->textures[ctx->texture_base + mode - 1];
    POLY_FT4 *packet = ctx->next++;
    setPolyFT4(packet);
    setSemiTrans(packet, 1);
    packet->tpage = getTPage(0, 1, texture->pixel_x, texture->pixel_y);
    packet->clut = getClut(texture->palette_x, texture->palette_y);
    packet->u0 = packet->u2 = glyph->u;
    packet->u1 = packet->u3 = glyph->u + glyph->width + 1;
    packet->v0 = packet->v1 = glyph->v;
    packet->v2 = packet->v3 = glyph->v + height;
    int32_t width = glyph->width * 2;
    packet->x0 = packet->x2 = x - 1;
    packet->x1 = packet->x3 = x + width;
    packet->y0 = packet->y1 = y;
    packet->y2 = packet->y3 = y + height;
    packet->r0 = packet->g0 = packet->b0 = color;
    addPrim(ctx->head, packet);
    ship_overlay_ft4(packet);
    return x + width + 2;
}
