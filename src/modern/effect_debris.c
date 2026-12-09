/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"

void ship_effect_debris(ShipEffects *ctx, const ShipDebrisEffects *state)
{
    ship_effect_camera(ctx);
    LINE_G2 *line = state->lines + state->buffer * state->debris.mask;
    for (int32_t i = 0; i < state->debris.mask - 1; ++i) {
        const DebrisRecord *record = &state->debris.records[i];
        if (!record->lifecycle[0] || !record[1].lifecycle[0])
            continue;
        int32_t points[4][3];
        for (unsigned p = 0; p < 2; ++p)
            for (unsigned a = 0; a < 3; ++a) {
                points[p * 2][a] = record[p].position[a];
                points[p * 2 + 1][a] =
                    (uint32_t)record[p].position[a] + (uint32_t)record[p].velocity[a];
            }
        ctx->scratch[3] = ship_asset_u32(record->head_rgb);
        ctx->scratch[4] = ship_asset_u32(record->tail_rgb);
        ctx->scratch[5] = ship_asset_u32(record[1].head_rgb);
        ctx->scratch[6] = ship_asset_u32(record[1].tail_rgb);
        ++i;
        ship_effect_four(ctx, points);
        if (ctx->scratch[12] & 0x80460000u)
            continue;
        for (unsigned p = 0; p < 2; ++p) {
            ship_asset_put32(&line[p].r0, ctx->scratch[3 + p * 2]);
            ship_asset_put32(&line[p].r1, ctx->scratch[4 + p * 2]);
            line[p].x0 = ctx->scratch[7 + p * 2];
            line[p].y0 = ctx->scratch[7 + p * 2] >> 16;
            line[p].x1 = ctx->scratch[8 + p * 2];
            line[p].y1 = ctx->scratch[8 + p * 2] >> 16;
            setlen(&line[p], 4);
            setcode(&line[p], 0x52);
            ship_renderer_link(ctx->renderer->ot + (ctx->scratch[11] >> 6) + 5, &line[p]);
            if (ship_scene_on) {
                /* The classic line inherits additive ABR from the ordering table. */
                SceneEffect draw = { .kind = SCENE_EFFECT_LINE, .corners = 2, .flags = SCENE_DRAW_SEMI,
                                     .tpage = 1u << 5 };
                const unsigned slot = i - 1 + p;
                draw.motion_key = SCENE_EFFECT_KEY_DEBRIS | slot << 16 | state->debris.lifetimes[slot];
                for (unsigned k = 0; k < 2; k++) {
                    for (unsigned a = 0; a < 3; a++) draw.xyz[k][a] = (uint32_t)points[p * 2 + k][a] + ctx->scratch[a];
                    ship_scene_effect_rgb(&draw, k, ctx->scratch[3 + p * 2 + k]);
                }
                const ShipDebrisWall *wall = state->debris.walls ? &state->debris.walls[slot] : NULL;
                if (wall && wall->point) {
                    draw.space |= SCENE_EFFECT_WALL;
                    draw.wall = (SceneWallPlane){
                        { wall->point->vx, wall->point->vy, wall->point->vz },
                        { wall->normal->vx, wall->normal->vy, wall->normal->vz },
                    };
                }
                ship_scene_effect_gte(ctx->renderer->gte, &draw, ctx->scratch + 7 + p * 2, "debris");
            }
        }
        line += 2;
    }
    if (state->trails_enabled)
        ship_effect_trails(ctx, state);
}
