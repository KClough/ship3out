/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "effect_simulation.h"

void ship_effect_events(ShipEffects *ctx, const ShipEffectBirths *births)
{
    ShipRenderer *renderer = ctx->renderer;
    Gte *g = renderer->gte;
    POLY_FT4 templates[2] = {0};
    ship_effect_camera(ctx);
    ship_effect_texture(&templates[0], ctx->event_texture, 1);
    ship_effect_texture(&templates[1], ctx->event_texture_two, 1);
    for (unsigned i = 0; i < *ctx->event_mask; ++i) {
        EventRec48 *record = &ctx->events[i];
        if (!record->active)
            continue;
        unsigned id = record->id;
        /* GP0 quantizes each puff before additive blending. At 8x the
         * divided tint is nearly black even on a white texel. Draw one
         * retail-strength sample per PAL update, keeping all samples in R.
         * A new slot not yet counted by the first substep was born at PAL. */
        const bool smoke = id == 4 && births;
        const bool extra = smoke && births->event_seen[i] == ctx->event_lifetimes[i] &&
                           (births->event[i] & SHIP_EFFECT_PHASE);
        const bool remastered = ship_scene_on && !ship_scene_classic;
        if (extra && !remastered)
            continue;
        /* Retail outcomes: 0-2 axis out of range, 3 culled, 4 drawn. */
        unsigned outcome = 0, line_outcome = 0;
        if (id < 6) {
            bool textured = id >= 2;
            void *packet = renderer->packets;
            renderer->packets += textured ? sizeof(POLY_FT4) : sizeof(POLY_F4);
            if (textured)
                ship_effect_uv(packet, &templates[id == 4]);
            outcome = ship_effect_project_axis(ctx, record->data);
            if (outcome == 3) {
                ctx->scratch[5] = id == 4 ? gte_read_data(g, 8) : gte_read_ctrl(g, 31);
                bool visible =
                    id == 4 ? (int32_t)ctx->scratch[4] > 0 : !(ctx->scratch[5] & 0x80460000u);
                outcome += visible;
                if (visible) {
                    uint32_t color = ship_effect_fade(g, smoke && !extra ? SHIP_SMOKE_RGB : record->src_word,
                                                      record->word_24);
                    int32_t sx = (uint16_t)ctx->scratch[3], sy = ctx->scratch[3] >> 16;
                    int32_t size = record->stack_arg2, half = size >> 1;
                    if (id == 4) {
                        int32_t fade = 4096 - (int32_t)ctx->scratch[5];
                        if (fade < 1024)
                            fade = 1024;
                        int32_t product = size * fade;
                        half = product >> 13;
                        size = product >> 12;
                    }
                    ShipOrderingTag *bucket = renderer->ot + (ctx->scratch[4] >> 6);
                    if (textured) {
                        POLY_FT4 *p = packet;
                        setlen(p, 9);
                        setcode(p, 0x2e);
                        setRGB0(p, color, color >> 8, color >> 16);
                        setXY4(p, sx - half, sy - half, sx - half + size, sy - half, sx - half,
                               sy - half + size, sx - half + size, sy - half + size);
                        if (!extra) ship_renderer_link(bucket, p);
                    } else {
                        POLY_F4 *p = packet;
                        setlen(p, 5);
                        setcode(p, 0x2a);
                        setRGB0(p, color, color >> 8, color >> 16);
                        setXY4(p, sx - half, sy - half, sx - half + size, sy - half, sx - half,
                               sy - half + size, sx - half + size, sy - half + size);
                        if (id == 1) {
                            DR_MODE *mode1 = (void *)renderer->packets;
                            renderer->packets += sizeof *mode1;
                            DR_MODE *mode2 = (void *)renderer->packets;
                            renderer->packets += sizeof *mode2;
                            SetDrawMode(mode1, 1, ctx->dither, GetTPage(0, 2, 0, 0), NULL);
                            SetDrawMode(mode2, 1, ctx->dither, GetTPage(0, 1, 0, 0), NULL);
                            ship_renderer_link(bucket, mode2);
                            ship_renderer_link(bucket, p);
                            ship_renderer_link(bucket, mode1);
                        } else
                            ship_renderer_link(bucket, p);
                    }
                    if (ship_scene_on) {
                        const int32_t anchor[3] = { record->data[0] + ctx->scratch[0],
                            record->data[1] + ctx->scratch[1], record->data[2] + ctx->scratch[2] };
                        SceneEffect draw = ship_scene_effect_rect(anchor, -half, -half, size, size);
                        if (id == 3 || id == 4) draw.space |= SCENE_EFFECT_VOLUME;
                        if (ctx->event_lifetimes)
                            draw.motion_key = SCENE_EFFECT_KEY_EVENT | (i << 16) | ctx->event_lifetimes[i];
                        if (textured) {
                            ship_scene_effect_ft4(&draw, packet);
                            if (smoke && !extra && remastered)
                                ship_scene_effect_flat(&draw, ship_effect_fade(g, record->src_word, record->word_24));
                        } else {
                            draw.flags = SCENE_DRAW_SEMI;
                            draw.tpage = (id == 1 ? 2u : 1u) << 5;
                            if (id == 1 && ship_scene_classic && ctx->dither) draw.tpage |= 0x200;
                            ship_scene_effect_flat(&draw, color);
                        }
                        ship_scene_effect_gte(g, &draw, ctx->scratch + 3, "event sprite");
                    }
                }
            }
        }
        if (record->pad_2c) {
            LINE_F2 *line = (void *)renderer->packets;
            renderer->packets += sizeof *line;
            line_outcome = 1 + ship_effect_project_axis(ctx, record->data);
            if (line_outcome == 4) {
                ctx->scratch[5] = gte_read_ctrl(g, 31);
                line_outcome += !(ctx->scratch[5] & 0x80460000u);
                if (!(ctx->scratch[5] & 0x80460000u)) {
                    setLineF2(line);
                    setcode(line, 0x42);
                    setRGB0(line, 255, 255, 255);
                    line->x0 = line->x1 = ctx->scratch[3];
                    line->y0 = line->y1 = ctx->scratch[3] >> 16;
                    ship_renderer_link(renderer->ot + (ctx->scratch[4] >> 6), line);
                    if (ship_scene_on) {
                        const int32_t anchor[3] = { record->data[0] + ctx->scratch[0],
                            record->data[1] + ctx->scratch[1], record->data[2] + ctx->scratch[2] };
                        SceneEffect draw = ship_scene_effect_rect(anchor, 0, 0, 1, 1);
                        draw.flags = SCENE_DRAW_SEMI;
                        draw.tpage = 1u << 5;
                        if (ship_scene_classic) draw.motion_key = SCENE_EFFECT_KEY_SPARK | i;
                        ship_scene_effect_flat(&draw, 0xffffff);
                        ship_scene_effect_gte(g, &draw, ctx->scratch + 3, "event spark");
                    }
                    record->pad_2c = 0;
                }
            }
        }
    }
}
