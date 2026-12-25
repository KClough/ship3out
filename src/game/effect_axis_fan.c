/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "ship_abort.h"

static void axis_point(const VECTOR *a, const VECTOR *b, int32_t radius, int32_t angle,
                       int32_t out[3])
{
    int32_t cosine = rcos(angle), sine = rsin(angle);
    const int32_t av[3] = {a->vx, a->vy, a->vz}, bv[3] = {b->vx, b->vy, b->vz};
    for (unsigned i = 0; i < 3; ++i) {
        int32_t ac = (uint32_t)av[i] * (uint32_t)cosine * (uint32_t)radius,
                as = (uint32_t)av[i] * (uint32_t)sine * (uint32_t)radius;
        int32_t bs = (uint32_t)bv[i] * (uint32_t)sine * (uint32_t)radius,
                bc = (uint32_t)bv[i] * (uint32_t)cosine * (uint32_t)radius;
        out[i] = (uint32_t)(ac >> 12) - (uint32_t)(as >> 12) + (uint32_t)(bs >> 12) +
                 (uint32_t)(bc >> 12);
    }
}

void ship_effect_axis_fan(ShipEffects *ctx, const VECTOR *pos, const VECTOR *a, const VECTOR *b,
                          int32_t radius, int32_t count, CVECTOR edge, CVECTOR center,
                          uint8_t alpha)
{
    if (count == 0)
        abort();
    int32_t step = 4096 / count, angle = 0, previous[3], next[3];
    ShipRenderer *renderer = ctx->renderer;
    Gte *g = renderer->gte;
    const ViewObject *camera = ctx->camera->object;
    uint32_t base[3] = {(uint32_t)pos->vx + (uint32_t)camera->x,
                        (uint32_t)pos->vy + (uint32_t)camera->y,
                        (uint32_t)pos->vz + (uint32_t)camera->z};
    axis_point(a, b, radius, 0, previous);
    uint32_t first_xy = 0;
#ifdef SHIP_DS3D
    int32_t last_bucket = -1;
#endif
    for (int32_t i = 0; i < count; ++i) {
        angle = (uint32_t)angle + (uint32_t)step;
        axis_point(a, b, radius, angle, next);
        ship_gte_vector(g, 0, base[0], base[1], base[2]);
        ship_gte_vector(g, 1, base[0] + (uint32_t)previous[0], base[1] + (uint32_t)previous[1],
                           base[2] + (uint32_t)previous[2]);
        ship_gte_vector(g, 2, base[0] + (uint32_t)next[0], base[1] + (uint32_t)next[1],
                           base[2] + (uint32_t)next[2]);
        gte_execute(g, 0x4a280030);
        const bool visible = !(gte_read_ctrl(g, 31) & 0x80460000u);
        uint32_t xy[3];
        if (visible) {
            for (unsigned j = 0; j < 3; ++j)
                xy[j] = gte_read_data(g, 12 + j);
            int32_t depth = (int32_t)gte_read_data(g, 19) - 64;
            if (depth < 0)
                depth = 0;
            POLY_G3 *p = (void *)renderer->packets;
            renderer->packets += sizeof *p;
            setPolyG3(p);
            setSemiTrans(p, 1);
            setXY3(p, xy[0], xy[0] >> 16, xy[1], xy[1] >> 16, xy[2], xy[2] >> 16);
            setRGB0(p, (center.r * alpha) >> 8, (center.g * alpha) >> 8, (center.b * alpha) >> 8);
            p->r1 = p->r2 = (edge.r * alpha) >> 8;
            p->g1 = p->g2 = (edge.g * alpha) >> 8;
            p->b1 = p->b2 = (edge.b * alpha) >> 8;
            ship_renderer_link(renderer->ot + (depth >> 6) + 5, p);
#ifdef SHIP_DS3D
            /* Link the mode last in each run: the OT draws it first. */
            if (last_bucket != -1 && last_bucket != (depth >> 6))
                ship_effect_drawmode(renderer, ctx->dither, 1, (last_bucket + 5) << 6);
            last_bucket = depth >> 6;
#endif
        }
        if (ship_scene_on) {
            if (!i) first_xy = gte_read_data(g, 13);
            if (!ship_scene_classic && i == count - 1 && angle != 4096) {
                /* Retail's integer angle step leaves a wedge (12 * 341).
                 * Close R's final triangle on the first vertex, after the
                 * Classic packet has consumed its original endpoint. */
                axis_point(a, b, radius, 0, next);
                xy[2] = first_xy;
            }
            SceneEffect draw = { .kind = SCENE_EFFECT_POLY, .corners = 3,
                .flags = SCENE_DRAW_SEMI, .tpage = 1u << 5,
                .color = {{(center.r * alpha) >> 8, (center.g * alpha) >> 8, (center.b * alpha) >> 8},
                          {(edge.r * alpha) >> 8, (edge.g * alpha) >> 8, (edge.b * alpha) >> 8},
                          {(edge.r * alpha) >> 8, (edge.g * alpha) >> 8, (edge.b * alpha) >> 8}} };
            for (unsigned k = 0; k < 3; k++) {
                draw.xyz[0][k] = base[k];
                draw.xyz[1][k] = base[k] + (uint32_t)previous[k];
                draw.xyz[2][k] = base[k] + (uint32_t)next[k];
            }
            ship_scene_effect_gte(g, &draw, visible ? xy : NULL, "axis glow");
        }
        memcpy(previous, next, sizeof previous);
    }
#ifdef SHIP_DS3D
    if (last_bucket != -1) ship_effect_drawmode(renderer, ctx->dither, 1, (last_bucket + 5) << 6);
#endif
}
