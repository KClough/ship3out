/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "hud_widgets_internal.h"
#include "hud_corners.h"
#include "scene_overlay.h"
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
    if (ctx->buffer < 0 || ctx->buffer > 2)
        abort();
    const int32_t shown = plan.frame;
    POLY_FT4 *quad = &ctx->resources->quads->rival_arrow_quads[ctx->buffer];
    if (plan.active) {
        quad->r0 = quad->g0 = quad->b0 = (uint8_t)ctx->shade;
        setSemiTrans(quad, 0);
    }
    if (shown != -1) {
        /* Retail copies the 15-entry table to the stack; other indices
         * would read neighbouring stack words. */
        if (shown < 0 || shown > 14)
            abort();
        int32_t direction = ctx->layout->arrow_table[shown];
        const QuadTextureResource *texture = ctx->resources->direction_icon_textures[direction];
        ShipHudCorners uv;
        ship_hud_corners_load(texture, uv);
        if (shown < 4) {
            ship_hud_corners_mirror(uv);
            ship_hud_corners_rotate(uv);
        } else if (shown >= 8) {
            if (shown < 11)
                ship_hud_corners_mirror(uv);
            else
                ship_hud_corners_rotate_back(uv);
        }
        int16_t x = (int16_t)ctx->layout->arrow_x[ctx->mode], y = (int16_t)ctx->layout->arrow_y[ctx->mode];
        quad->x0 = quad->x2 = x;
        quad->x1 = quad->x3 = (int16_t)(x + 32);
        quad->y0 = quad->y1 = y;
        quad->y2 = quad->y3 = (int16_t)(y + 15);
        quad->u0 = (uint8_t)uv[0][0];
        quad->v0 = (uint8_t)uv[0][1];
        quad->u1 = (uint8_t)uv[1][0];
        quad->v1 = (uint8_t)uv[1][1];
        quad->u2 = (uint8_t)uv[2][0];
        quad->v2 = (uint8_t)uv[2][1];
        quad->u3 = (uint8_t)uv[3][0];
        quad->v3 = (uint8_t)uv[3][1];
        quad->tpage = getTPage(0, 0, texture->pixel_x, texture->pixel_y);
        quad->clut = texture->header.component_2_or_clut;
        if (plan.active)
            ship_overlay_link_ft4(ctx->renderer->ot, quad);
    }
    if ((uint32_t)(ctx->mode - 1) >= 4) {
        POLY_FT4 *plate = ship_effect_texture_rect(ctx->renderer, ctx->resources->pickup_and_rival_textures[3],
            (int16_t)ctx->layout->rival_x[ctx->mode], (int16_t)ctx->layout->rival_y[ctx->mode], 32, 16, 1, 1, 0);
        /* The standalone additive plate is only useful as the arrow's backing. */
        if (shown != -1 && plan.active) ship_overlay_ft4(plate);
        ship_renderer_link(ctx->renderer->ot, plate);
    }
}

void ship_hud_rival_arrow(ShipHudWidgets *ctx, const ShipHudRival *rival, Ship *ships,
                          int32_t self, Racer *racer)
{
    const ShipHudArrowPlan plan = ship_hud_rival_arrow_advance(rival, ships, self, racer);
    ship_hud_rival_arrow_emit(ctx, plan);
}
