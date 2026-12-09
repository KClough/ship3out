/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"
void ship_effect_screen_sprite(ShipEffects *ctx, int32_t x, int32_t y, int32_t depth, int32_t size,
                               CVECTOR color, int32_t fade, const int32_t relative[3])
{
    POLY_FT4 *packet = (void *)ctx->renderer->packets;
    ctx->renderer->packets += sizeof *packet;
    uint32_t rgb = ship_effect_fade(ctx->renderer->gte,
                                    color.r | ((uint32_t)color.g << 8) | ((uint32_t)color.b << 16),
                                    ((255 - (uint8_t)fade) << 4) & 0xf0);
    setPolyFT4(packet);
    setSemiTrans(packet, 1);
    packet->r0 = rgb;
    packet->g0 = rgb >> 8;
    packet->b0 = rgb >> 16;
    int32_t left = (int16_t)x - (size >> 1), top = (int16_t)y - (size >> 1);
    packet->x0 = packet->x2 = left;
    packet->x1 = packet->x3 = left + size;
    packet->y0 = packet->y1 = top;
    packet->y2 = packet->y3 = top + size;
    const QuadTextureResource *texture = ctx->event_texture;
    packet->u0 = texture->u_top_left[0];
    packet->v0 = texture->v_top_left[0];
    packet->u1 = texture->u_top_right[0];
    packet->v1 = texture->v_top_right[0];
    packet->u2 = texture->u_bottom_left[0];
    packet->v2 = texture->v_bottom_left[0];
    packet->u3 = texture->u_bottom_right[0];
    packet->v3 = texture->v_bottom_right[0];
    packet->tpage = getTPage(0, 1, texture->pixel_x, texture->pixel_y);
    packet->clut = getClut(texture->palette_x, texture->palette_y);
    addPrim(&ctx->renderer->ot[depth >> 6], packet);
    if (ship_scene_on && relative) {
        SceneEffect draw = ship_scene_effect_rect(relative, -(size >> 1), -(size >> 1), size, size);
        ship_scene_effect_ft4(&draw, packet);
        const uint32_t xy = (uint16_t)x | (uint32_t)(uint16_t)y << 16;
        ship_scene_effect_gte(ctx->renderer->gte, &draw, &xy, "screen sprite");
    }
}
