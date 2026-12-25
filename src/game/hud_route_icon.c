/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "ship_abort.h"

ShipHudRoutePlan ship_hud_route_icon_advance(int32_t mode, const ShipHudRoute *route,
                                             const Ship *ship, Racer *racer, HudBlink *blink)
{
    if (route->challenge || route->speed->route == 999)
        return (ShipHudRoutePlan){0};
    /* Retail copies the 21-entry cycle to the stack; the phase only steps
     * between 0 and 20, and a larger one would read other stack words. */
    if (racer->route_icon_phase > 20)
        abort();
    ShipHudRoutePlan plan = {.enabled = true, .phase = racer->route_icon_phase};
    bool hazard = false;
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
                plan.lit = true;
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
    if (!plan.lit)
        blink->timer = -1;
    if (blink->timer > 0 && ++blink->on >= 5) {
        blink->on = 0;
        --blink->timer;
    }
    plan.draw = plan.lit && (!(blink->timer & 1) || racer->route_icon_running == 1 ||
                             blink->timer == -1);
    if ((uint32_t)(mode - 1) >= 2)
        plan.pit_mode = plan.lit ? 7 : !hazard || (blink->on++ & 4) ? 9 : 7;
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
    return plan;
}

void ship_hud_route_icon_emit(ShipHudWidgets *ctx, ShipHudRoutePlan plan)
{
    if (!plan.enabled)
        return;
    const ShipHudLayout *layout = ctx->layout;
    const unsigned phase = plan.phase;
    const unsigned transform = phase < 3 ? HUD_TURN : phase < 7 ? HUD_MIRROR | HUD_TURN :
                               phase < 11 ? 0 : phase < 14 ? HUD_MIRROR :
                               phase < 17 ? HUD_TURN_BACK : HUD_MIRROR | HUD_TURN_BACK;
    HudImage *image = plan.draw ? ctx->resources->direction_icon_textures[layout->icon_cycle[phase]] : NULL;
    hud_direction(ctx, image, layout->route_icon_x[ctx->mode], layout->route_icon_y[ctx->mode],
                  transform, false, plan.lit, plan.draw);
    if (plan.pit_mode)
        hud_label(ctx, (const uint8_t *)layout->pit_label, layout->pit_x[ctx->mode],
                  layout->pit_y[ctx->mode], plan.pit_mode);
}

void ship_hud_route_icon(ShipHudWidgets *ctx, const ShipHudRoute *route, const Ship *ship,
                         Racer *racer, HudBlink *blink)
{
    const ShipHudRoutePlan plan = ship_hud_route_icon_advance(ctx->mode, route, ship, racer, blink);
    ship_hud_route_icon_emit(ctx, plan);
}
