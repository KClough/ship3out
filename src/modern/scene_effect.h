#ifndef SHIP_MODERN_SCENE_EFFECT_H
#define SHIP_MODERN_SCENE_EFFECT_H

#include "scene_record.h"
#include <string.h>

static inline void ship_scene_effect_rgb(SceneEffect *draw, unsigned corner, uint32_t rgb)
{
    draw->color[corner][0] = rgb;
    draw->color[corner][1] = rgb >> 8;
    draw->color[corner][2] = rgb >> 16;
}

static inline void ship_scene_effect_flat(SceneEffect *draw, uint32_t rgb)
{
    for (unsigned k = 0; k < draw->corners; k++) ship_scene_effect_rgb(draw, k, rgb);
}

/* Only material is shared with the classic primitive. Source geometry is
 * supplied separately; the renderer never reads its projected vertices. */
static inline void ship_scene_effect_ft4(SceneEffect *draw, const POLY_FT4 *poly)
{
    draw->flags = SCENE_DRAW_TEXTURED | ((poly->code & 2) ? SCENE_DRAW_SEMI : 0);
    draw->tpage = poly->tpage;
    draw->clut = poly->clut;
    draw->uv[0] = poly->u0 | (uint16_t)poly->v0 << 8;
    draw->uv[1] = poly->u1 | (uint16_t)poly->v1 << 8;
    draw->uv[2] = poly->u2 | (uint16_t)poly->v2 << 8;
    draw->uv[3] = poly->u3 | (uint16_t)poly->v3 << 8;
    ship_scene_effect_flat(draw, poly->r0 | (uint32_t)poly->g0 << 8 | (uint32_t)poly->b0 << 16);
}

static inline SceneEffect ship_scene_effect_rect(const int32_t anchor[3], int32_t x, int32_t y,
                                                int32_t w, int32_t h)
{
    SceneEffect draw = { .kind = SCENE_EFFECT_PIXELS, .corners = 4,
        .sprite.offset = {{x, y}, {x + w, y}, {x, y + h}, {x + w, y + h}} };
    memcpy(draw.sprite.anchor, anchor, sizeof draw.sprite.anchor);
    return draw;
}

static inline void ship_scene_effect_gte(const Gte *gte, const SceneEffect *draw, const uint32_t *xy,
                                         const char *name)
{
    const SceneEffectCamera view = ship_scene_effect_camera(gte);
    ship_scene_effect(&view, draw, xy, name);
}

#endif
