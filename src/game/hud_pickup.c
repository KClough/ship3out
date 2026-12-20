/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "scene_overlay.h"
#include "ship_abort.h"
void ship_hud_pickup(ShipHudWidgets *ctx, const Ship *ship, const Racer *racer)
{
    ship_hud_pickup_emit(ctx, ship->pickup, racer->pickup_blink_timer, ship->flags, ship->flags_ec);
}

void ship_hud_pickup_emit(ShipHudWidgets *ctx, int32_t pickup, int32_t blink, uint32_t flags, uint32_t flags_ec)
{
    const ShipHudLayout *layout = ctx->layout;
    const ShipHudResources *resources = ctx->resources;
    const int32_t mode = ctx->mode;
    if ((uint32_t)(mode - 1) < 2 && pickup == 0)
        return;
    const int opaque = !(flags & 0x4000) && !(flags_ec & 0x30000);
    if (pickup > 0 && (blink == 0 || (blink & 15) >= 8)) {
        /* Fourteen icons and three buffered quads. */
        if (pickup > 14 || ctx->buffer < 0 || ctx->buffer > 2)
            abort();
        QuadTextureResource *icon = resources->pickup_icon_textures[pickup - 1];
        POLY_FT4 *quad = ship_effect_texture_rect(ctx->renderer, icon,
                                                  (int16_t)(layout->pickup_icon_x[mode] + 4),
                                                  (int16_t)layout->pickup_icon_y[mode], 64, 16,
                                                  !opaque, 0, 0);
        /* Retail refreshes this buffer's DAT_801ce19c quad UVs (8 texels
         * narrower) without linking it. */
        POLY_FT4 *narrow = &ctx->resources->quads->pickup_narrow_quads[ctx->buffer];
        narrow->u0 = icon->u_top_left[0];
        narrow->v0 = icon->v_top_left[0];
        narrow->u1 = (uint8_t)(icon->u_top_right[0] - 8);
        narrow->v1 = icon->v_top_right[0];
        narrow->u2 = icon->u_bottom_left[0];
        narrow->v2 = icon->v_bottom_left[0];
        narrow->u3 = (uint8_t)(icon->u_bottom_right[0] - 8);
        narrow->v3 = icon->v_bottom_right[0];
        ship_overlay_link_ft4(ctx->renderer->ot, quad);
    }
    QuadTextureResource *plate;
    switch (pickup) {
    case 1: case 2: case 3: case 4: case 5: case 11: case 12:
        plate = resources->pickup_and_rival_textures[1];
        break;
    case 6: case 7: case 8: case 9: case 10: case 13:
        plate = resources->pickup_and_rival_textures[4];
        break;
    default:
        plate = NULL;
        break;
    }
    POLY_FT4 *first;
    if (plate) {
        first = ship_effect_texture_rect(ctx->renderer, plate, (int16_t)layout->pickup_x[mode],
                                         (int16_t)layout->pickup_y[mode], 32, 16, !opaque, 0, 0);
        ctx->text->next = (void *)ctx->renderer->packets;
        ctx->text->head = ctx->renderer->ot;
        ship_text_string(ctx->text, (const uint8_t *)&layout->pickup_labels[pickup * 3],
                         layout->pickup_label_x[mode], layout->pickup_label_y[mode], opaque ? 7 : 9,
                         ctx->screen_mode, ctx->font_override);
        ctx->renderer->packets = (void *)ctx->text->next;
    } else
        first = ship_effect_texture_rect(ctx->renderer, resources->pickup_and_rival_textures[0],
                                         (int16_t)layout->pickup_x[mode],
                                         (int16_t)layout->pickup_y[mode], 32, 16, 1, 0, 0);
    POLY_FT4 *frame = ship_effect_texture_rect(ctx->renderer, resources->frame_textures[0],
                                               (int16_t)layout->pickup_frame_x[mode],
                                               (int16_t)layout->pickup_frame_y[mode], 64, 16, 1, 1, 0);
    ship_overlay_link_ft4(ctx->renderer->ot, first);
    ship_overlay_link_ft4(ctx->renderer->ot, frame);
}
