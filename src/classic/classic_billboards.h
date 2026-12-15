#ifndef SHIP_CLASSIC_BILLBOARDS_H
#define SHIP_CLASSIC_BILLBOARDS_H

#include "classic_camera.h"
#include "classic_surface.h"
#include "quad_record.h"

/* A slot alone is not an identity: a new shot can reuse it within one PAL tick. */
static const SceneRaceWeapon *classic_burst_live(const SceneRaceMotion *motion, uint32_t key)
{
    const uint32_t owner = SCENE_OWNER_WEAPON | ((key >> 6) & 0xffffu);
    const SceneRaceWeapon *shot = &motion->weapon[owner & 31u];
    return motion->phase && shot->owner == owner ? shot : NULL;
}

/* Return a world point. Marker keys include side and sweep number, so a
 * restart never interpolates across the checkpoint. Weapons are already at
 * the current PAL endpoint; only predict their travel if no substep flew. */
static void classic_billboard_position(int32_t position[3], const DecodedScene *scene, unsigned v,
                                       const SceneEffect *draw, const SceneRaceWeapon *shot)
{
    const bool board = draw->kind == SCENE_EFFECT_BILLBOARD;
    const int32_t *anchor = board ? draw->billboard.anchor : draw->xyz[0];
    const uint32_t key = draw->motion_key;
    const bool marker = (key & 0xf0000000u) == SCENE_EFFECT_KEY_MARKER;
    for (unsigned a = 0; a < 3; ++a)
        position[a] = (uint32_t)anchor[a] - scene->views[v].view.position[a];
    if (shot) {
        /* The first 32 layers are scattered around the charging core. */
        for (unsigned a = 0; a < 3; ++a) {
            const uint32_t offset = (key & 63u) < 32 ? (uint32_t)position[a] - draw->billboard.origin[a] : 0;
            position[a] = shot->position[a] + offset;
        }
        return;
    }
    if (!key || !scene->previous || !scene->motion.steps || (!marker && !scene->motion.phase)) return;
    const DecodedEffect *old = scene_previous_effect(scene, v, key);
    if (!old || old->draw.kind != draw->kind || old->draw.space != draw->space) return;
    const int32_t *before = board ? old->draw.billboard.anchor : old->draw.xyz[0];
    const double t = (double)scene->motion.phase / scene->motion.steps;
    for (unsigned a = 0; a < 3; ++a) {
        const int32_t past = (uint32_t)before[a] - scene->previous_views[v].view.position[a];
        const int32_t travel = (uint32_t)position[a] - past;
        position[a] = (uint32_t)(marker ? past : position[a]) + (uint32_t)(int32_t)SDL_round(travel * t);
    }
}

/* Notify lowers both the shot and its glow to the floor before inserting
 * the core. The motion block contains the unlowered projectile position. */
static void classic_burst_glow(const DecodedScene *scene, unsigned v, const DecodedEffect *fan,
                               SceneRaceWeapon *ground, ShipRenderer *r)
{
    const SceneEffect *first = &fan->draw;
    const SceneRaceWeapon *shot = classic_burst_live(&scene->motion, first->motion_key);
    if (shot) {
        /* Fourth vertices of the first two triangles carry the PAL floor. */
        const int32_t *p = first->xyz[3], *n = fan[1].draw.xyz[3];
        const VECTOR plane = {p[0], p[1], p[2], 0};
        const VECTOR point = {shot->position[0], shot->position[1], shot->position[2], 0};
        const int32_t depth = ship_effect_plane_distance(r->gte, plane, point, (Normal){n[0], n[1], n[2]});
        ground->owner = shot->owner;
        for (unsigned a = 0; a < 3; ++a)
            ground->position[a] = (uint32_t)shot->position[a] - ((int32_t)((uint32_t)depth * n[a]) >> 12);
    }
    int32_t center[3];
    classic_billboard_position(center, scene, v, first, shot ? ground : NULL);
    uint32_t shift[3], origin[3];
    for (unsigned a = 0; a < 3; ++a) {
        origin[a] = (uint32_t)center[a] + r->translation[a];
        shift[a] = origin[a] - first->xyz[0][a];
    }
    uint32_t xy[4];
    ship_gte_four(r->gte, first->xyz + 1, fan[2].draw.xyz + 1, shift, xy);
    classic_surface_fan(r, origin, xy, first->color[0]);
}

static void classic_billboards_submit(const DecodedScene *scene, unsigned v, const SceneView *camera,
                                       ShipRenderer *r, const float *live_eye)
{
    const DecodedView *view = scene->views + v;
    SceneRaceWeapon floor[SCENE_RACE_WEAPONS] = {0};
    uint32_t glows = 0;
    size_t first = view->effects_first;
    /* Weapon notifies precede the single billboard batch. The fan is drawn
     * even if no transient slots remain or the billboard batch overflows. */
    for (; first < view->effects_end; ++first) {
        const DecodedEffect *fan = scene->effects + first;
        if (fan->draw.kind == SCENE_EFFECT_BILLBOARD) break;
        if (!view->view.classic_live) continue; /* PAL retains the native plasma fan. */
        const uint32_t key = fan->draw.motion_key;
        if ((key & 0xf000003fu) != (SCENE_EFFECT_KEY_WEAPON | 36u) || first + 3 >= view->effects_end) continue;
        unsigned i = 0;
        while (i < 4 && fan[i].draw.kind == SCENE_EFFECT_POLY && fan[i].draw.corners == 3 &&
               (fan[i].draw.space & SCENE_EFFECT_DECAL) && fan[i].draw.motion_key == key + i) ++i;
        const unsigned slot = (key >> 6) & 31u;
        if (i != 4 || (glows & (1u << slot))) continue;
        glows |= 1u << slot;
        classic_burst_glow(scene, v, fan, &floor[slot], r);
        first += 3;
    }
    if (first == view->effects_end) return;

    /* The owner stamp and insertion flags were applied before recording.
     * Feed the native projector all eligible records, not just PAL hits:
     * it clips in the new eye and rejects the entire batch on the 49th hit. */
    QuadRecord quads[511 + 64 + 6];
    unsigned count = 0;
    const DecodedEffect *boards = scene->effects + first;
    while (first + count < view->effects_end && count < SDL_arraysize(quads)) {
        const SceneEffect *draw = &boards[count].draw;
        if (draw->kind != SCENE_EFFECT_BILLBOARD) break;
        const uint32_t key = draw->motion_key, group = key & 0xf0000000u;
        const SceneRaceWeapon *shot = NULL;
        if (group == SCENE_EFFECT_KEY_WEAPON || group == SCENE_EFFECT_KEY_PLASMA) {
            shot = classic_burst_live(&scene->motion, key);
            const SceneRaceWeapon *ground = &floor[(key >> 6) & 31u];
            if (shot && ground->owner == shot->owner) shot = ground;
        }
        QuadRecord *quad = &quads[count++];
        classic_billboard_position(quad->pos, scene, v, draw, shot);
        quad->unk0c = draw->billboard.width;
        quad->unk0e = draw->billboard.height;
        quad->flags = 0x8000;
        quad->unk12 = draw->billboard.turn - draw->billboard.captured_roll;
    }
    /* Measure the roll change about the eye in 4096ths of a turn. Retain
     * the authored roll when the sampled and recorded bases coincide. */
    const float s = live_eye ? live_eye[1] : camera->rotation[1];
    const float c = live_eye ? live_eye[4] : camera->rotation[4];
    const float s0 = view->view.rotation[1], c0 = view->view.rotation[4];
    const int roll = s == s0 && c == c0 ? 0 :
        (int)SDL_roundf(SDL_atan2f(s * c0 - c * s0, c * c0 + s * s0) * (2048 / SDL_PI_F));
    /* The projector saves the lens translation in BK, then overwrites TR
     * for every corner. Leave the live world transform for the next pass. */
    Gte g = *r->gte;
    for (unsigned a = 0; a < 3; ++a) gte_write_ctrl(&g, 13 + a, gte_read_ctrl(&g, 5 + a));
    ShipRenderer projection = {.gte = &g, .width = r->width, .height = r->height};
    memcpy(projection.translation, camera->position, sizeof projection.translation);
    ShipBillboardProjection projected[49];
    /* Only Full expands the billboard set beyond the retail budget. Keep
     * input order across chunks so equal-depth insertion stays LIFO. */
    const unsigned batch = view->view.classic_full ? 48 : count;
    for (unsigned start=0;start<count;start+=batch) {
      const int hits = ship_renderer_billboards(&projection, quads+start, sizeof *quads,
                                                 SDL_min(count-start,batch), -roll, camera->aspect, projected);
      for (int i = 0; i < hits; ++i) {
        const SceneEffect *draw = &boards[start+projected[i].index].draw;
        const uint32_t *xy = projected[i].sxy;
        POLY_FT4 *poly = (void *)r->packets;
        r->packets += sizeof *poly;
        setPolyFT4(poly);
        setSemiTrans(poly, draw->flags & SCENE_DRAW_SEMI);
        setRGB0(poly, draw->color[0][0], draw->color[0][1], draw->color[0][2]);
        setXY4(poly, xy[0], xy[0] >> 16, xy[1], xy[1] >> 16, xy[2], xy[2] >> 16, xy[3], xy[3] >> 16);
        setUV4(poly, draw->uv[0], draw->uv[0] >> 8, draw->uv[1], draw->uv[1] >> 8,
               draw->uv[2], draw->uv[2] >> 8, draw->uv[3], draw->uv[3] >> 8);
        poly->clut = draw->clut;
        poly->tpage = draw->tpage;
        ship_renderer_link(r->ot + projected[i].depth, poly);
      }
    }
}

#endif
