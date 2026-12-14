#ifndef SHIP_CLASSIC_WAKE_H
#define SHIP_CLASSIC_WAKE_H

#include "classic_surface.h"
#include "../scene/scene.h"

/* The road sample already uses the live eye and nozzle to pick a receiver.
 * Project the native 1280-unit diamond, not a clipped decal on the R mesh. */
static void classic_road_fan(ShipRenderer *r, const SceneRoadGlow *road)
{
    int32_t rim[4][3];
    uint32_t center[3], xy[4];
    for (unsigned a = 0; a < 3; ++a) {
        center[a] = (uint32_t)road->center[a] + r->translation[a];
        rim[0][a] = (-1280 * road->across[a]) >> 12;
        rim[1][a] = (-1280 * road->along[a]) >> 12;
        rim[2][a] = (1280 * road->across[a]) >> 12;
        rim[3][a] = (1280 * road->along[a]) >> 12;
    }
    ship_gte_four(r->gte, rim, rim + 2, center, xy);
    classic_surface_fan(r, center, xy, road->rgb);
}

static void classic_road_glint(ShipRenderer *r, const SceneEffect *draw)
{
    const int32_t *at = draw->glint.center;
    ship_gte_vector(r->gte, 0, (uint32_t)at[0] + r->translation[0],
                    (uint32_t)at[1] + r->translation[1], (uint32_t)at[2] + r->translation[2]);
    gte_execute(r->gte, SHIP_GTE_RTPS);
    const uint32_t xy = gte_read_data(r->gte, 14);
    const int x = (int16_t)xy, y = (int16_t)(xy >> 16), z = gte_read_data(r->gte, 19);
    const int dot = SDL_max(2, 6 - (z >> 8) + draw->glint.size_jitter);
    POLY_FT4 *p = (void *)r->packets;
    r->packets += sizeof *p;
    setPolyFT4(p);
    setSemiTrans(p, 1);
    setRGB0(p, draw->color[0][0], draw->color[0][1], draw->color[0][2]);
    setXY4(p, x-dot, y-dot, x+dot, y-dot, x-dot, y+dot, x+dot, y+dot);
    setUV4(p, draw->uv[0], draw->uv[0] >> 8, draw->uv[1], draw->uv[1] >> 8,
              draw->uv[2], draw->uv[2] >> 8, draw->uv[3], draw->uv[3] >> 8);
    p->tpage = draw->tpage;
    p->clut = draw->clut;
    ship_renderer_link(r->ot + (SDL_max(0, z - 128) >> 6), p);
}

/* Face f connects ring points f+1 and f. The second and fourth corners
 * therefore give the two rings in native projection order. Only the head
 * is attached to the ship; every older ring stays where it was emitted. */
static void classic_wing_strip(ShipRenderer *r, const SceneView *base, const SceneView *camera,
                               const SceneRacePose *live, const DecodedEffect *faces, size_t count)
{
    uint32_t xy[2][4];
    const uint32_t key = faces->draw.motion_key;
    for (unsigned link = 0; link < 6 && count >= 4; ++link, faces += 4, count -= 4) {
        for (unsigned f = 0; f < 4; ++f) {
            const SceneEffect *face = &faces[f].draw;
            if (face->motion_key != key + link * 4 + f || face->kind != SCENE_EFFECT_POLY ||
                face->corners != 4) return;
        }
        uint32_t flag = 0;
        for (unsigned side = link ? 1 : 0; side < 2; ++side) {
            SVECTOR points[4];
            for (unsigned f = 0; f < 4; ++f) {
                const int32_t *at = faces[f].draw.xyz[1 + 2 * side];
                int16_t point[3];
                if (!side && live) {
                    /* The native tip points are already narrow. Undo the
                     * PAL translation modulo 16 bits before turning them. */
                    int16_t local[3];
                    for (unsigned k = 0; k < 3; ++k)
                        local[k] = (uint32_t)at[k] - base->position[k] - live->origin[k];
                    for (unsigned a = 0; a < 3; ++a) {
                        double pos = (double)live->position[a] + camera->position[a];
                        for (unsigned k = 0; k < 3; ++k)
                            pos += live->rotation[3*a+k] / 4096.0 * local[k];
                        point[a] = (int32_t)SDL_round(pos);
                    }
                } else {
                    for (unsigned a = 0; a < 3; ++a)
                        point[a] = (uint32_t)at[a] - base->position[a] + camera->position[a];
                }
                points[f] = (SVECTOR){point[0], point[1], point[2], 0};
            }
            flag = ship_effect_project_tip(r->gte, points, xy[(link + side) & 1], !side);
            if (!side && (flag & 0x80460000u)) return;
        }
        ShipOrderingTag *bucket = r->ot + (gte_read_data(r->gte, 19) >> 6) + 5;
        const uint32_t *front = xy[link & 1], *back = xy[(link + 1) & 1];
        for (unsigned f = 0; f < 4; ++f) {
            const unsigned next = (f + 1) & 3;
            const uint8_t (*rgb)[3] = faces[f].draw.color;
            POLY_G4 *p = (void *)r->packets;
            r->packets += sizeof *p;
            setPolyG4(p);
            setSemiTrans(p, 1);
            setRGB0(p, rgb[0][0], rgb[0][1], rgb[0][2]);
            setRGB1(p, rgb[1][0], rgb[1][1], rgb[1][2]);
            setRGB2(p, rgb[2][0], rgb[2][1], rgb[2][2]);
            setRGB3(p, rgb[3][0], rgb[3][1], rgb[3][2]);
            setXY4(p, front[next], front[next] >> 16, front[f], front[f] >> 16,
                      back[next], back[next] >> 16, back[f], back[f] >> 16);
            ship_renderer_link(bucket, p);
        }
        if (flag & 0x80460000u) return;
    }
}

static void classic_wings_submit(const DecodedScene *scene, unsigned v, const SceneView *camera, ShipRenderer *r)
{
    const DecodedView *view = &scene->views[v];
    unsigned strips = 0;
    for (size_t i = view->effects_first; i < view->effects_end && strips < 2 * SCENE_SHIP_COUNT; ++i) {
        const uint32_t key = scene->effects[i].draw.motion_key;
        if ((key & 0xf00fffffu) != SCENE_EFFECT_KEY_EXHAUST) continue;
        const unsigned layer = (key >> 20) & 255u, part = layer % SCENE_EXHAUST_LAYERS;
        if (part != SCENE_EXHAUST_TIP0 && part != SCENE_EXHAUST_TIP1) continue;
        const SceneRacePose *live = scene_live_pose(&scene->motion, layer / SCENE_EXHAUST_LAYERS);
        if (live && !scene->motion.phase && !live->pitch_fraction) live = NULL;
        classic_wing_strip(r, &view->view, camera, live, scene->effects + i, view->effects_end - i);
        ++strips;
    }
}

#endif
