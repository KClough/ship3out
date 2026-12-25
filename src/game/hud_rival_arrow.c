/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "ship_geometry.h"
#include "ship_neighbor.h"
#include "ship_abort.h"
static int32_t wanted_arrow(const ShipHudRival *rival, Ship *ships, int32_t self)
{
    int32_t found = ship_neighbor_forward(ships, rival->order, rival->order_count, self);
    if (found == -1)
        return -1;
    int32_t gap = rival->slots[ships[self].lap_slot].pos - rival->slots[ships[found].lap_slot].pos;
    if (gap < 0)
        gap += rival->lap_length;
    if (gap >= 40)
        return -1;
    int16_t theirs, mine, longitudinal;
    ship_face_offsets(rival->circuit, ships, (int16_t)found, &theirs, &longitudinal);
    ship_face_offsets(rival->circuit, ships, (int16_t)self, &mine, &longitudinal);
    int32_t direction;
    if (gap >= 9) {
        int16_t angle = (int16_t)ship_abs(theirs - mine);
        direction = angle < 15 ? 3 : angle < 30 ? 2 : angle < 45 ? 1 : 0;
        return theirs > mine ? 10 - direction : direction + 4;
    }
    direction = gap < 2 ? 0 : gap < 4 ? 1 : gap < 6 ? 2 : 3;
    return theirs > mine ? 14 - direction : direction;
}

ShipHudArrowPlan ship_hud_rival_arrow_advance(const ShipHudRival *rival, Ship *ships,
                                              int32_t self, Racer *racer)
{
    racer->rival_arrow_target_frame = wanted_arrow(rival, ships, self);
    int32_t shown = -1;
    if (racer->rival_arrow_frame != -1 || racer->rival_arrow_target_frame != -1)
        ++racer->rival_arrow_step_ticks;
    int step = racer->rival_arrow_step_ticks >= 2 || (racer->rival_arrow_frame == -1 && racer->rival_arrow_target_frame != -1);
    if (step) {
        racer->rival_arrow_step_ticks = 0;
        if (racer->rival_arrow_frame != racer->rival_arrow_target_frame) {
            if (racer->rival_arrow_target_frame == -1) {
                shown = racer->rival_arrow_frame;
                racer->rival_arrow_frame = -1;
            } else
                racer->rival_arrow_frame += racer->rival_arrow_frame < racer->rival_arrow_target_frame ? 1 : -1;
        }
    }
    const bool active = racer->rival_arrow_target_frame != -1;
    return (ShipHudArrowPlan){active ? racer->rival_arrow_frame : shown, active};
}

void ship_hud_rival_arrow_emit(ShipHudWidgets *ctx, ShipHudArrowPlan plan)
{
    const int32_t shown = plan.frame;
    /* The direction table contains exactly fifteen entries. */
    if (shown < -1 || shown > 14) abort();
    const ShipHudLayout *layout = ctx->layout;
    HudImage *image = shown == -1 ? NULL : ctx->resources->direction_icon_textures[layout->arrow_table[shown]];
    const unsigned transform = shown < 4 ? HUD_MIRROR | HUD_TURN : shown < 8 ? 0 :
                               shown < 11 ? HUD_MIRROR : HUD_TURN_BACK;
    const bool visible = shown != -1 && plan.active;
    hud_direction(ctx, image, layout->arrow_x[ctx->mode], layout->arrow_y[ctx->mode],
                  transform, true, plan.active, visible);
    if ((uint32_t)(ctx->mode - 1) >= 4)
        hud_sprite(ctx, ctx->resources->pickup_and_rival_textures[3], layout->rival_x[ctx->mode],
                   layout->rival_y[ctx->mode], 32, 16, HUD_ADD | (visible ? 0 : HUD_BACKING_ONLY));
}

void ship_hud_rival_arrow(ShipHudWidgets *ctx, const ShipHudRival *rival, Ship *ships,
                          int32_t self, Racer *racer)
{
    const ShipHudArrowPlan plan = ship_hud_rival_arrow_advance(rival, ships, self, racer);
    ship_hud_rival_arrow_emit(ctx, plan);
}
