/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"

void ship_effect_flare(ShipEffects *ctx, const VECTOR *pos, int32_t size, CVECTOR color,
                       uint8_t alpha, unsigned output)
{
    ShipRenderer *renderer = ctx->renderer;
    Gte *g = renderer->gte;
    const ViewObject *camera = ctx->camera->object;
    const bool record = (output & SHIP_FLARE_SCENE) && ship_scene_on;
    const int32_t anchor[3] = { (uint32_t)pos->vx + camera->x, (uint32_t)pos->vy + camera->y,
                                (uint32_t)pos->vz + camera->z };
    bool visible = false;
    uint32_t xy[8];
    int32_t depth[8];
    int32_t extent = (int32_t)((uint32_t)size * 3) >> 1, spread = extent / 12, small = extent >> 1;
    int32_t offsets[8][2] = {{-spread, -spread}, {spread, spread},  {extent, -extent},
                             {-extent, extent},  {spread, -spread}, {-spread, spread},
                             {-small, -small},   {small, small}};
    if (output & SHIP_FLARE_CLASSIC) {
        for (unsigned a = 0; a < 3; ++a) gte_write_data(g, 9 + a, (uint32_t)anchor[a]);
        gte_execute(g, 0x4a498012);
        int32_t x = gte_read_data(g, 9), y = gte_read_data(g, 10), z = gte_read_data(g, 11);
        uint32_t saved[3], flags[8];
        for (unsigned a = 0; a < 3; ++a) saved[a] = gte_read_ctrl(g, 5 + a);
        ship_gte_vector(g, 0, 0, 0, 0);
        for (unsigned i = 0; i < 8; ++i) {
            gte_write_ctrl(g, 5, (int16_t)((uint32_t)x + (uint32_t)offsets[i][0]));
            gte_write_ctrl(g, 6, (int16_t)((uint32_t)y + (uint32_t)offsets[i][1]));
            gte_write_ctrl(g, 7, (int16_t)z);
            gte_execute(g, 0x4a180001);
            xy[i] = gte_read_data(g, 14);
            depth[i] = gte_read_data(g, 19);
            flags[i] = gte_read_ctrl(g, 31);
        }
        for (unsigned a = 0; a < 3; ++a) gte_write_ctrl(g, 5 + a, saved[a]);
        visible = !((flags[0] | flags[4]) & 0x80460000u) && depth[0] > 0 && depth[4] > 0;
    }
    if (!visible && !record) return;
    const unsigned indices[4][3] = {{0, 1, 2}, {0, 1, 3}, {4, 5, 6}, {4, 5, 7}};
    for (unsigned i = 0; i < 4; ++i) {
        const uint8_t red = (color.r * alpha) >> 8, green = (color.g * alpha) >> 8, blue = (color.b * alpha) >> 8;
        unsigned a = indices[i][0], b = indices[i][1], c = indices[i][2];
        if (visible) {
            POLY_G3 *p = (void *)renderer->packets;
            renderer->packets += sizeof *p;
            setPolyG3(p);
            setSemiTrans(p, 1);
            p->r0 = p->r1 = red;
            p->g0 = p->g1 = green;
            p->b0 = p->b1 = blue;
            p->r2 = p->g2 = p->b2 = 0;
            setXY3(p, xy[a], xy[a] >> 16, xy[b], xy[b] >> 16, xy[c], xy[c] >> 16);
            int32_t d = depth[a] - 64;
            if (d < 0) d = 0;
            ship_renderer_link(renderer->ot + (d >> 6) + 5, p);
        }
        if (record) {
            SceneEffect draw = { .kind = SCENE_EFFECT_FAN, .corners = 3,
                .flags = SCENE_DRAW_SEMI, .tpage = 1u << 5,
                .space = SCENE_EFFECT_FLARE | (output & SHIP_FLARE_SOCKET ? SCENE_EFFECT_SOCKET : 0),
                .sprite.anchor = {anchor[0], anchor[1], anchor[2]},
                .color = {{red, green, blue}, {red, green, blue}} };
            for (unsigned k = 0; k < 3; k++)
                memcpy(draw.sprite.offset[k], offsets[indices[i][k]], sizeof offsets[0]);
            ship_scene_effect_gte(g, &draw, visible ? (const uint32_t[]){xy[a], xy[b], xy[c]} : NULL, "flare");
        }
    }
#ifdef SHIP_DS3D
    /* All four triangles share Z. The hardware model jobs bypass GP0,
     * so the page inherited here need not carry the nozzle's additive ABR. */
    if (visible)
        ship_effect_drawmode(renderer, ctx->dither, 1, (depth[0] > 64 ? depth[0] - 64 : 0) + 5 * 64);
#endif
}
