/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "ship_abort.h"

void ship_effect_screen_fan(ShipEffects *ctx, const VECTOR *pos, int32_t size, int32_t count,
                            CVECTOR edge, CVECTOR center, uint8_t alpha, unsigned output)
{
    if (count == 0)
        abort(); /* Retail division trap, not a fake empty fan. */
    int32_t step = 4096 / count;
    ShipRenderer *renderer = ctx->renderer;
    Gte *g = renderer->gte;
    const ViewObject *camera = ctx->camera->object;
    const bool classic = output & SHIP_FLARE_CLASSIC;
    const bool observe = (output & SHIP_FLARE_SCENE) && ship_scene_on;
    SceneEffectCamera view;
    SceneEffect draw;
    if (observe) {
        view = ship_scene_effect_camera(g);
        draw = (SceneEffect){ .kind = SCENE_EFFECT_FAN, .corners = 3,
            .flags = SCENE_DRAW_SEMI, .tpage = 1u << 5,
            .space = SCENE_EFFECT_FLARE | (output & SHIP_FLARE_SOCKET ? SCENE_EFFECT_SOCKET : 0),
            .sprite.anchor = { (uint32_t)pos->vx + camera->x, (uint32_t)pos->vy + camera->y,
                              (uint32_t)pos->vz + camera->z },
            .color = {{(center.r * alpha) >> 8, (center.g * alpha) >> 8, (center.b * alpha) >> 8},
                      {(edge.r * alpha) >> 8, (edge.g * alpha) >> 8, (edge.b * alpha) >> 8},
                      {(edge.r * alpha) >> 8, (edge.g * alpha) >> 8, (edge.b * alpha) >> 8}} };
    }
    int16_t base[3];
    uint32_t saved[3], center_xy = 0, previous = 0;
    unsigned bucket = 5;
    if (classic) {
        gte_write_data(g, 9, (int16_t)((uint32_t)pos->vx + (uint32_t)camera->x));
        gte_write_data(g, 10, (int16_t)((uint32_t)pos->vy + (uint32_t)camera->y));
        gte_write_data(g, 11, (int16_t)((uint32_t)pos->vz + (uint32_t)camera->z));
        gte_execute(g, 0x4a498012);
        for (unsigned a = 0; a < 3; ++a) {
            base[a] = gte_read_data(g, 9 + a);
            saved[a] = gte_read_ctrl(g, 5 + a);
            gte_write_ctrl(g, 5 + a, base[a]);
        }
        ship_gte_vector(g, 0, 0, 0, 0);
        gte_execute(g, 0x4a180001);
        center_xy = gte_read_data(g, 14);
#ifdef SHIP_DS3D
        /* Unlike the sampled PS1 halo, the DS halo is depth tested. */
        const unsigned z = gte_read_data(g, 19);
        if (gte_read_ctrl(g, 31) & 0x80460000u) {
            for (unsigned a = 0; a < 3; ++a) gte_write_ctrl(g, 5 + a, saved[a]);
            return;
        }
        if (z > 64) bucket += (z - 64) >> 6;
#endif
    }
    int32_t angle = 0;
    /* Even a negative count projects the first rim vertex in Classic. */
    for (int32_t i = -1; i == -1 || i < count; ++i) {
        int32_t cosine = (int32_t)((uint32_t)size * (uint32_t)rcos(angle)) >> 12;
        int32_t sine = (int32_t)((uint32_t)size * (uint32_t)rsin(angle)) >> 12;
        uint32_t next = 0;
        if (classic) {
            gte_write_ctrl(g, 5, (int16_t)((uint32_t)base[0] + (uint32_t)cosine - (uint32_t)sine));
            gte_write_ctrl(g, 6, (int16_t)((uint32_t)base[1] + (uint32_t)sine + (uint32_t)cosine));
            gte_write_ctrl(g, 7, base[2]);
            gte_execute(g, 0x4a180001);
            next = gte_read_data(g, 14);
        }
        if (observe) {
            draw.sprite.offset[2][0] = cosine - sine;
            draw.sprite.offset[2][1] = sine + cosine;
            if (i >= 0)
                ship_scene_effect(&view, &draw, classic ? (const uint32_t[]){center_xy, previous, next} : NULL, "screen glow");
            memcpy(draw.sprite.offset[1], draw.sprite.offset[2], sizeof draw.sprite.offset[1]);
        }
        if (classic && i >= 0) {
            POLY_G3 *p = (void *)renderer->packets;
            renderer->packets += sizeof *p;
            setPolyG3(p);
            setSemiTrans(p, 1);
            setXY3(p, center_xy, center_xy >> 16, previous, previous >> 16, next, next >> 16);
            setRGB0(p, (center.r * alpha) >> 8, (center.g * alpha) >> 8, (center.b * alpha) >> 8);
            p->r1 = p->r2 = (edge.r * alpha) >> 8;
            p->g1 = p->g2 = (edge.g * alpha) >> 8;
            p->b1 = p->b2 = (edge.b * alpha) >> 8;
            ship_renderer_link(renderer->ot + bucket, p);
        }
        previous = next;
        angle = (uint32_t)angle + (uint32_t)step;
    }
#ifdef SHIP_DS3D
    if (classic && count > 0) ship_effect_drawmode(renderer, ctx->dither, 1, bucket << 6);
#endif
    if (classic)
        for (unsigned a = 0; a < 3; ++a) gte_write_ctrl(g, 5 + a, saved[a]);
}

void ship_effect_halo(ShipEffects *effects, unsigned index, const VECTOR *pos, CVECTOR color,
                      int32_t volume, int32_t page, unsigned output)
{
    const CVECTOR black = {0};
    const int32_t half = volume >> 1;
    const bool record = ship_scene_on && (output & SHIP_FLARE_SCENE);
    if (record) ship_scene_exhaust_begin(index, SCENE_EXHAUST_INNER);
    ship_effect_screen_fan(effects, pos, half, 8, black, color, volume, output);
    if (record) ship_scene_exhaust_begin(index, SCENE_EXHAUST_OUTER);
    ship_effect_screen_fan(effects, pos, 190, 8, black, (CVECTOR){128, 64, 0, 0}, half, output);
    if (half) {
        if (record) ship_scene_exhaust_begin(index, SCENE_EXHAUST_HOT);
        ship_effect_screen_fan(effects, pos, half + page - (volume >> 3),
                               8, black, (CVECTOR){half, half, half, 0}, 128, output);
    }
    if (record) ship_scene_exhaust_end();
}
