/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"

static void reflector_fade(const ShipHudWidgets *ctx, HudStatusIcon *icon, HudImage *const *frames)
{
    /* Detached PAL advances phase by four per update. The outer pictures
     * cover both sides of each reversal, so they have twice the dwell. */
    const unsigned tick = (uint32_t)ctx->phase >> 2;
    const unsigned frame = (tick >> 1) & 7;
    icon->span = frame == 7 || frame == 0 || frame == 3 || frame == 4 ? 4 : 2;
    icon->age = (tick & 1) + (frame == 0 || frame == 4 ? 2 : 0);
    const int32_t next = ship_hud_icon_frame(11, (int32_t)((tick + icon->span - icon->age) * 4u), 0, 0);
    icon->next_image = frames[next];
}

int32_t ship_hud_icon(ShipHudWidgets *ctx, const Ship *ship, int32_t timer5, int32_t timer11)
{
    return ship_hud_icon_emit(ctx, ship->autopilot_time_left, ship->flags, ship->flags_ec, timer5, timer11);
}

int32_t ship_hud_icon_emit(ShipHudWidgets *ctx, int32_t autopilot, uint32_t flags, uint32_t flags_ec,
                           int32_t timer5, int32_t timer11)
{
    const bool small = ctx->screen_mode != 0;
    const int base = small ? ctx->resources->compact_hud_icon_texture_base : ctx->resources->full_hud_icon_texture_base;
    HudStatusIcon icon = {.x = small ? ctx->layout->icon_position[ctx->mode] : 18, .y = 38,
                          .width = small ? 64 : 112, .height = small ? 16 : 39,
                          .shade = small ? 128 : ctx->shade};
    if (autopilot && ctx->disabled != 1) {
        if (autopilot <= 64 && (ctx->tick & 15) >= 8) return 0;
        icon.image = ctx->textures[base + (small ? 13 : 2)];
    } else if (!(flags & 4)) {
        return 0;
    } else if (flags_ec & 0x10000) {
        icon.image = ctx->textures[base + (small ? 14 : 1)];
        icon.shade = (rsin((uint32_t)ctx->phase << 6) >> 7) + 64;
        if (ship_scene_on) {
            const uint32_t next = (uint32_t)ctx->phase + (ctx->disabled ? 0u : 2u * (uint32_t)ctx->speed_scale);
            icon.pulse = true;
            icon.next_shade = (rsin(next << 6) >> 7) + 64;
        }
    } else if (flags & 0x4000) {
        const int frame = ship_hud_icon_frame(5, ctx->phase, timer5, timer11);
        icon.image = ctx->textures[base + (small ? 15 : 4) + frame];
    } else if (flags_ec & 0x20000) {
        HudImage *const *frames = ctx->textures + base + (small ? 31 : 21);
        icon.image = frames[ship_hud_icon_frame(11, ctx->phase, timer5, timer11)];
        if (small) {
            icon.width = 62;
            icon.height = 15;
        } else {
            icon.x = 50;
        }
        /* A hit has distinct flash artwork. Never fade into or out of it. */
        if (ship_scene_on && !timer11 && !ctx->disabled && ctx->speed_scale == 2)
            reflector_fade(ctx, &icon, frames);
    } else {
        return 0;
    }
    hud_status(ctx, &icon);
    return 1;
}
