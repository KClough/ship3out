/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "asset.h"
#include "wipe/scene.h"

#include <string.h>
void ship_effect_hull(ShipRenderer *ctx, const ShipHull *hull, const ViewCamera *camera,
                      const uint8_t color[3])
{
    Gte *g = ctx->gte;
    const MATRIX *light = hull->light;
    for (unsigned i = 0; i <= hull->vertex_last; ++i) {
        const int16_t *v = hull->vertices + i * 3;
        for (unsigned word = 0; word < 5; ++word)
            gte_write_ctrl(g, 8 + word, ship_matrix_rotation_word(light, word));
        ship_gte_vector(g, 0, v[(i & 1) ? 1 : 0], v[(i & 1) ? 2 : 1], v[(i & 1) ? 0 : 2]);
        gte_execute(g, 0x4a4a6012);
        hull->workspace[i].vx =
            gte_read_data(g, 9) + (uint32_t)hull->transform->x + (uint32_t)camera->object->x;
        hull->workspace[i].vy =
            gte_read_data(g, 10) + (uint32_t)hull->transform->y + (uint32_t)camera->object->y;
        hull->workspace[i].vz =
            gte_read_data(g, 11) + (uint32_t)hull->transform->z + (uint32_t)camera->object->z;
    }
    const uint8_t *section = hull->sections;
    for (unsigned i = 0; i < hull->section_count; ++i) {
        unsigned kind = section[0];
        if (kind == 1 || kind == 3) {
            section += 12;
            continue;
        }
        if (kind != 2 && kind != 4)
            continue;
        uint32_t xy[4];
        unsigned first = 0;
        if (kind == 4) {
            const SVECTOR *v = &hull->workspace[section[16]];
            ship_gte_vector(g, 0, v->vx, v->vy, v->vz);
            gte_execute(g, 0x4a180001);
            xy[0] = gte_read_data(g, 14);
            first = 1;
        }
        for (unsigned j = 0; j < 3; ++j) {
            const SVECTOR *v = &hull->workspace[section[16 + first + j]];
            ship_gte_vector(g, j, v->vx, v->vy, v->vz);
        }
        gte_execute(g, 0x4a280030);
        for (unsigned j = 0; j < 3; ++j)
            xy[first + j] = gte_read_data(g, 12 + j);
        gte_execute(g, 0x4b400006);
        int32_t winding = gte_read_data(g, 24);
        if (kind == 2) gte_execute(g, SHIP_GTE_AVSZ3);
        else gte_execute(g, SHIP_GTE_AVSZ4);
        const uint8_t *before = hull->observe ? ctx->packets : NULL;
        if (kind == 2) {
            POLY_FT3 *p = (void *)ctx->packets;
            ctx->packets += sizeof *p;
            setPolyFT3(p);
            setRGB0(p, color[0], color[1], color[2]);
            p->clut = ship_asset_u16(section + 4);
            p->tpage = ship_asset_u16(section + 6);
            p->u0 = section[8];
            p->v0 = section[9];
            p->u1 = section[10];
            p->v1 = section[11];
            p->u2 = section[12];
            p->v2 = section[13];
            p->x0 = xy[0];
            p->y0 = xy[0] >> 16;
            p->x1 = xy[1];
            p->y1 = xy[1] >> 16;
            p->x2 = xy[2];
            p->y2 = xy[2] >> 16;
            ship_renderer_link(ctx->ot, p);
        } else if (gte_read_data(g, 7) > 0 && winding < 0) {
            POLY_FT4 *p = (void *)ctx->packets;
            ctx->packets += sizeof *p;
            setPolyFT4(p);
            setRGB0(p, color[0], color[1], color[2]);
            p->clut = ship_asset_u16(section + 4);
            p->tpage = ship_asset_u16(section + 6);
            p->u0 = section[8];
            p->v0 = section[9];
            p->u1 = section[10];
            p->v1 = section[11];
            p->u2 = section[12];
            p->v2 = section[13];
            p->u3 = section[14];
            p->v3 = section[15];
            p->x0 = xy[0];
            p->y0 = xy[0] >> 16;
            p->x1 = xy[1];
            p->y1 = xy[1] >> 16;
            p->x2 = xy[2];
            p->y2 = xy[2] >> 16;
            p->x3 = xy[3];
            p->y3 = xy[3] >> 16;
            ship_renderer_link(ctx->ot, p);
        }
        if (hull->observe) {
            SceneModelFace face = { .corners = kind == 2 ? 3 : 4, .flags = SCENE_DRAW_TEXTURED,
                .clut = ship_asset_u16(section + 4), .tpage = ship_asset_u16(section + 6) };
            for (unsigned k = 0; k < face.corners; k++) {
                face.indices[k] = section[16 + k];
                face.uv[k] = ship_asset_u16(section + 8 + 2 * k);
                memcpy(face.color[k], color, 3);
            }
            hull->observe(&face, NULL);
            if (before != ctx->packets) hull->observe(&face, xy);
        }
        section += 24;
    }
}
