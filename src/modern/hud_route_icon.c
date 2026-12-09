/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_widgets.h"
#include "hud_corners.h"
#include "scene_overlay.h"
#include "ship_abort.h"
static void draw_icon(ShipHudWidgets *ctx, POLY_FT4 *quad, const QuadTextureResource *texture,
                      ShipHudCorners uv)
{
    const ShipHudLayout *layout = ctx->layout;
    int16_t x = (int16_t)layout->route_icon_x[ctx->mode], y = (int16_t)layout->route_icon_y[ctx->mode];
    quad->u0 = (uint8_t)uv[0][0];
    quad->v0 = (uint8_t)uv[0][1];
    quad->u1 = (uint8_t)uv[1][0];
    quad->v1 = (uint8_t)uv[1][1];
    quad->u2 = (uint8_t)uv[2][0];
    quad->v2 = (uint8_t)uv[2][1];
    quad->u3 = (uint8_t)uv[3][0];
    quad->v3 = (uint8_t)uv[3][1];
    quad->x0 = quad->x2 = x;
    quad->x1 = quad->x3 = (int16_t)(x + 32);
    quad->y0 = quad->y1 = y;
    quad->y2 = quad->y3 = (int16_t)(y + 15);
    quad->tpage = getTPage(0, 0, texture->pixel_x, texture->pixel_y);
    quad->clut = texture->header.component_2_or_clut;
    ship_overlay_link_ft4(ctx->renderer->ot, quad);
}
void ship_hud_route_icon(ShipHudWidgets *ctx, const ShipHudRoute *route, const Ship *ship,
                         Racer *racer, HudBlink *blink)
{
    if (route->challenge || route->speed->route == 999)
        return;
    /* Retail copies the 21-entry cycle to the stack; the phase only steps
     * between 0 and 20, and a larger one would read other stack words. */
    if (racer->route_icon_phase > 20 || ctx->buffer < 0 || ctx->buffer > 2)
        abort();
    int32_t icon = ctx->layout->icon_cycle[racer->route_icon_phase];
    int show = 0, enabled = 1, hazard = 0;
    int ahead = (ship->flags & 8) != 0;
    if ((route->speed->route_icon_sense != route->mirror) ? ahead : !ahead) {
        if (racer->route_icon_closing == 0)
            racer->route_icon_running = 1;
    } else if (racer->route_icon_closing == 1)
        racer->route_icon_running = 1;
    const Section *section = ship->section;
    if (!(section->flags & 0x10)) {
        int32_t target = ahead ? route->speed->route
                               : (uint16_t)(route->speed->backward_warning_route_bytes[0] |
                                            route->speed->backward_warning_route_bytes[1] << 8);
        const Section *cursor = section;
        for (int i = 0; i < 26; ++i) {
            if (cursor->route == target) {
                show = 1;
                if (blink->timer == -1 && racer->route_icon_running == 0)
                    *blink = (HudBlink){5, 0};
                break;
            }
            cursor = ahead ? cursor->next : cursor->prev;
        }
    } else {
        const TrackFace *face = &route->circuit->faces[section->face];
        hazard = (face[0].flags & 0x40) || (face[1].flags & 0x40);
    }
    POLY_FT4 *quad = &ctx->resources->route_icon_quads[ctx->buffer];
    uint8_t shade = show ? (uint8_t)ctx->shade : 0;
    quad->r0 = quad->g0 = quad->b0 = shade;
    setSemiTrans(quad, !show);
    if (!show) {
        enabled = 0;
        blink->timer = -1;
    }
    const QuadTextureResource *texture = ctx->resources->direction_icon_textures[icon];
    ShipHudCorners uv;
    ship_hud_corners_load(texture, uv);
    uint32_t phase = racer->route_icon_phase;
    if (phase < 3)
        ship_hud_corners_rotate(uv);
    else if (phase < 7) {
        ship_hud_corners_mirror(uv);
        ship_hud_corners_rotate(uv);
    } else if (phase >= 11) {
        if (phase < 14)
            ship_hud_corners_mirror(uv);
        else if (phase < 17)
            ship_hud_corners_rotate_back(uv);
        else {
            ship_hud_corners_mirror(uv);
            ship_hud_corners_rotate_back(uv);
        }
    }
    if (blink->timer > 0 && ++blink->on >= 5) {
        blink->on = 0;
        --blink->timer;
    }
    if (!(blink->timer & 1) || (racer->route_icon_running == 1 && enabled) ||
        (blink->timer == -1 && show))
        draw_icon(ctx, quad, texture, uv);
    if ((uint32_t)(ctx->mode - 1) >= 2) {
        int32_t mode = show ? 7 : !hazard || (blink->on++ & 4) ? 9 : 7;
        ctx->text->next = (void *)ctx->renderer->packets;
        ctx->text->head = ctx->renderer->ot;
        ship_text_string(ctx->text, (const uint8_t *)ctx->layout->pit_label,
                         ctx->layout->pit_x[ctx->mode], ctx->layout->pit_y[ctx->mode], mode,
                         ctx->screen_mode, ctx->font_override);
        ctx->renderer->packets = (void *)ctx->text->next;
    }
    if (racer->route_icon_running && ++racer->route_icon_substep == 1) {
        racer->route_icon_substep = 0;
        racer->route_icon_phase += racer->route_icon_closing == 0 ? 1 : -1;
        if (racer->route_icon_phase == 20) {
            racer->route_icon_running = 0;
            racer->route_icon_closing = 1;
        }
        if (racer->route_icon_phase == 0) {
            racer->route_icon_running = 0;
            racer->route_icon_closing = 0;
        }
    }
}
