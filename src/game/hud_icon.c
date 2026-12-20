/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "scene_overlay.h"
static void icon_uv(POLY_FT4 *packet, const QuadTextureResource *texture, int right)
{
    packet->u0 = texture->u_top_left[0];
    packet->v0 = texture->v_top_left[0];
    packet->u1 = texture->u_top_right[0] + right;
    packet->v1 = texture->v_top_right[0];
    packet->u2 = texture->u_bottom_left[0];
    packet->v2 = texture->v_bottom_left[0];
    packet->u3 = texture->u_bottom_right[0] + right;
    packet->v3 = texture->v_bottom_right[0];
}

static POLY_FT4 *icon_quad(ShipHudWidgets *ctx, const QuadTextureResource *texture, uint8_t shade,
                           int16_t x, int16_t y, int16_t width, int16_t height)
{
    POLY_FT4 *packet = (void *)ctx->renderer->packets;
    ctx->renderer->packets += sizeof *packet;
    setPolyFT4(packet);
    setSemiTrans(packet, 1);
    packet->tpage = getTPage(0, 1, texture->pixel_x, texture->pixel_y);
    packet->clut = texture->header.component_2_or_clut;
    icon_uv(packet, texture, 0);
    packet->x0 = packet->x2 = x;
    packet->x1 = packet->x3 = x + width;
    packet->y0 = packet->y1 = y;
    packet->y2 = packet->y3 = y + height;
    packet->r0 = packet->g0 = packet->b0 = shade;
    return packet;
}

static bool reflector_fade(const ShipHudWidgets *ctx, const POLY_FT4 *packet,
                           const QuadTextureResource *const *frames)
{
    /* Detached PAL advances phase by four per update. The outer pictures
     * cover both sides of each reversal, so they have twice the dwell. */
    const unsigned tick = (uint32_t)ctx->phase >> 2;
    const unsigned frame = (tick >> 1) & 7;
    const unsigned span = frame == 7 || frame == 0 || frame == 3 || frame == 4 ? 4 : 2;
    const unsigned age = (tick & 1) + (frame == 0 || frame == 4 ? 2 : 0);
    const int32_t next = ship_hud_icon_frame(11, (int32_t)((tick + span - age) * 4u), 0, 0);
    const QuadTextureResource *texture = frames[next];
    POLY_FT4 uv;
    icon_uv(&uv, texture, ctx->screen_mode ? -8 : 0);
    const uint8_t du = uv.u0 - packet->u0, dv = uv.v0 - packet->v0;
    if ((uint8_t)(uv.u1 - packet->u1) != du || (uint8_t)(uv.v1 - packet->v1) != dv ||
        (uint8_t)(uv.u2 - packet->u2) != du || (uint8_t)(uv.v2 - packet->v2) != dv ||
        (uint8_t)(uv.u3 - packet->u3) != du || (uint8_t)(uv.v3 - packet->v3) != dv)
        return false;

    SceneOverlay draw = ship_overlay_ft4_draw(packet);
    draw.flags |= SCENE_DRAW_FADE;
    draw.fade.tpage = getTPage(0, 1, texture->pixel_x, texture->pixel_y);
    draw.fade.clut = texture->header.component_2_or_clut;
    draw.fade.uv_shift = du | (uint16_t)dv << 8;
    draw.fade_time.age = age;
    draw.fade_time.span = span;
    ship_scene_overlay(&draw, NULL);
    return true;
}

int32_t ship_hud_icon(ShipHudWidgets *ctx, const Ship *ship, int32_t timer5, int32_t timer11)
{
    return ship_hud_icon_emit(ctx, ship->autopilot_time_left, ship->flags, ship->flags_ec, timer5, timer11);
}

int32_t ship_hud_icon_emit(ShipHudWidgets *ctx, int32_t autopilot, uint32_t flags, uint32_t flags_ec,
                           int32_t timer5, int32_t timer11)
{
    int32_t base = ctx->resources->full_hud_icon_texture_base, small = ctx->resources->compact_hud_icon_texture_base,
            x = (int16_t)ctx->layout->icon_position[ctx->mode];
    const QuadTextureResource *icon = NULL;
    const QuadTextureResource *const *reflector = NULL;
    POLY_FT4 *packet = NULL;
    /* PAL 2X-8X: the cloak icon's pulse ramps to the next update's clock,
     * which advances by twice the speed scale (to be validated). */
    const uint32_t next_phase = (uint32_t)ctx->phase + (ctx->disabled ? 0u : 2u * (uint32_t)ctx->speed_scale);
    const uint8_t later_shade = (uint8_t)((rsin(next_phase << 6) >> 7) + 64);
    const CVECTOR later = {later_shade, later_shade, later_shade, 0};
    const CVECTOR *next = NULL;
    if (autopilot && ctx->disabled != 1) {
        if (autopilot > 64 || (ctx->tick & 15) < 8) {
            if (!ctx->screen_mode)
                packet = icon_quad(ctx, ctx->textures[base + 2], ctx->shade, 18, 38, 112, 39);
            else {
                icon = ctx->textures[small + 13];
                packet = ship_effect_texture_rect(ctx->renderer, icon, x, 38, 64, 16, 1, 1, 0);
            }
        }
    } else if (flags & 4) {
        if (!ctx->screen_mode) {
            int32_t shade = (rsin((uint32_t)ctx->phase << 6) >> 7) + 64;
            if (flags_ec & 0x10000) {
                packet = icon_quad(ctx, ctx->textures[base + 1], shade, 18, 38, 112, 39);
                next = &later;
            } else if (flags & 0x4000)
                packet = icon_quad(
                    ctx,
                    ctx->textures[base + ship_hud_icon_frame(5, ctx->phase, timer5, timer11) + 4],
                    ctx->shade, 18, 38, 112, 39);
            else if (flags_ec & 0x20000) {
                reflector = ctx->textures + base + 21;
                packet = icon_quad(ctx, reflector[ship_hud_icon_frame(11, ctx->phase, timer5, timer11)],
                                   ctx->shade, 50, 38, 112, 39);
            }
        } else if (flags_ec & 0x10000) {
            icon = ctx->textures[small + 14];
            packet =
                icon_quad(ctx, icon, (rsin((uint32_t)ctx->phase << 6) >> 7) + 64, x, 38, 64, 16);
            next = &later;
        } else if (flags & 0x4000) {
            icon = ctx->textures[small + ship_hud_icon_frame(5, ctx->phase, timer5, timer11) + 15];
            packet = ship_effect_texture_rect(ctx->renderer, icon, x, 38, 64, 16, 1, 1, 0);
        } else if (flags_ec & 0x20000) {
            reflector = ctx->textures + small + 31;
            icon = reflector[ship_hud_icon_frame(11, ctx->phase, timer5, timer11)];
            packet = ship_effect_texture_rect(ctx->renderer, icon, x, 38, 62, 15, 1, 1, 0);
        }
    }
    if (!packet)
        return 0;
    if (icon)
        icon_uv(packet, icon, -8);
    /* A hit uses distinct flash artwork; don't fade into or out of it. */
    if (ship_scene_on && reflector && !timer11 && !ctx->disabled && ctx->speed_scale == 2 &&
        reflector_fade(ctx, packet, reflector))
        ship_renderer_link(ctx->renderer->ot, packet);
    else
        ship_overlay_link_ft4_next(ctx->renderer->ot, packet, next);
    return 1;
}
