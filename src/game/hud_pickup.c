/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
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
        hud_sprite(ctx, resources->pickup_icon_textures[pickup - 1], (int16_t)layout->pickup_icon_x[mode] + 4,
                   layout->pickup_icon_y[mode], 64, 16, HUD_PICKUP | (opaque ? HUD_OPAQUE : HUD_HALF));
    }
    HudImage *plate;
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
    if (plate)
        hud_label(ctx, (const uint8_t *)&layout->pickup_labels[pickup * 3],
                  layout->pickup_label_x[mode], layout->pickup_label_y[mode], opaque ? 7 : 9);
    hud_sprite(ctx, plate ? plate : resources->pickup_and_rival_textures[0],
               layout->pickup_x[mode], layout->pickup_y[mode], 32, 16, plate && opaque ? HUD_OPAQUE : HUD_HALF);
    hud_sprite(ctx, resources->frame_textures[0], layout->pickup_frame_x[mode],
               layout->pickup_frame_y[mode], 64, 16, HUD_ADD);
}
