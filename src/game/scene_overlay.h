#ifndef SHIP_GAME_SCENE_OVERLAY_H
#define SHIP_GAME_SCENE_OVERLAY_H

#include <libgte.h>
#include "renderer.h"
#include "scene_record.h"

static inline void ship_overlay_ft4_material(SceneOverlay *draw, const POLY_FT4 *p)
{
    draw->flags = SCENE_DRAW_TEXTURED | ((p->code & 2) ? SCENE_DRAW_SEMI : 0);
    if (p->code & 1) draw->space |= SCENE_OVERLAY_RAW;
    draw->tpage = p->tpage;
    draw->clut = p->clut;
    draw->uv[0] = p->u0 | (uint16_t)p->v0 << 8;
    draw->uv[1] = p->u1 | (uint16_t)p->v1 << 8;
    draw->uv[2] = p->u2 | (uint16_t)p->v2 << 8;
    draw->uv[3] = p->u3 | (uint16_t)p->v3 << 8;
    for (unsigned k = 0; k < 4; k++) {
        draw->color[k][0] = p->r0;
        draw->color[k][1] = p->g0;
        draw->color[k][2] = p->b0;
    }
}

static inline SceneOverlay ship_overlay_ft4_draw(const POLY_FT4 *p)
{
    SceneOverlay draw = { .corners = 4,
        .xy = {{p->x0, p->y0}, {p->x1, p->y1}, {p->x2, p->y2}, {p->x3, p->y3}} };
    ship_overlay_ft4_material(&draw, p);
    return draw;
}

/* PAL 2X-8X: with `next`, the overlay's colour ramps to it (corner 0's) by
 * the next PAL update. */
static inline void ship_overlay_ramp(SceneOverlay *draw, const CVECTOR *next)
{
    if (!next) return;
    draw->flags |= SCENE_DRAW_RAMP;
    draw->next_rgb[0] = next->r;
    draw->next_rgb[1] = next->g;
    draw->next_rgb[2] = next->b;
}

/* At these call sites the vertices are already authored in picture pixels,
 * not projected by G. Share the resolved layout and atlas/material data. */
static inline void ship_overlay_ft4_next(const POLY_FT4 *p, const CVECTOR *next)
{
    if (ship_scene_on) {
        SceneOverlay draw = ship_overlay_ft4_draw(p);
        ship_overlay_ramp(&draw, next);
        ship_scene_overlay(&draw, NULL);
    }
}

static inline void ship_overlay_ft4(const POLY_FT4 *p)
{
    ship_overlay_ft4_next(p, NULL);
}

static inline void ship_overlay_link_ft4_next(ShipOrderingTag *bucket, POLY_FT4 *p, const CVECTOR *next)
{
    ship_overlay_ft4_next(p, next);
    ship_renderer_link(bucket, p);
}

static inline void ship_overlay_link_ft4(ShipOrderingTag *bucket, POLY_FT4 *p)
{
    ship_overlay_link_ft4_next(bucket, p, NULL);
}

static inline void ship_overlay_gauge(ShipOrderingTag *bucket, POLY_FT4 *p, uint16_t index,
                                     uint16_t width, int16_t original, bool cap)
{
    if (ship_scene_on) {
        SceneOverlay draw = { .corners = 4, .space = SCENE_OVERLAY_GAUGE,
            .gauge = {index, width, original},
            .xy = {{p->x0, p->y0}, {p->x1, p->y1}, {p->x2, p->y2}, {p->x3, p->y3}} };
        /* A cap moves as a unit; on the fill only the right edge moves. */
        if (cap) draw.gauge.index += SCENE_GAUGES;
        ship_overlay_ft4_material(&draw, p);
        ship_scene_overlay(&draw, NULL);
        if (ship_scene_classic_live)
            ship_scene_classic_patch(p, SCENE_PATCH_GAUGE, ship_scene_overlay_count() - 1);
    }
    ship_renderer_link(bucket, p);
}

static inline void ship_overlay_color(SceneOverlay *draw, CVECTOR rgb)
{
    for (unsigned k = 0; k < draw->corners; k++) {
        draw->color[k][0] = rgb.r;
        draw->color[k][1] = rgb.g;
        draw->color[k][2] = rgb.b;
    }
}

static inline void ship_overlay_flat_next(const int16_t xy[4][2], CVECTOR rgb, unsigned blend,
                                          bool semi, const CVECTOR *next)
{
    if (!ship_scene_on) return;
    SceneOverlay draw = { .corners = 4, .flags = semi ? SCENE_DRAW_SEMI : 0, .tpage = blend << 5 };
    for (unsigned k = 0; k < 4; k++) {
        draw.xy[k][0] = xy[k][0];
        draw.xy[k][1] = xy[k][1];
    }
    ship_overlay_color(&draw, rgb);
    ship_overlay_ramp(&draw, next);
    ship_scene_overlay(&draw, NULL);
}

static inline void ship_overlay_flat(const int16_t xy[4][2], CVECTOR rgb, unsigned blend, bool semi)
{
    ship_overlay_flat_next(xy, rgb, blend, semi, NULL);
}

static inline void ship_overlay_stamp(const SceneEffectCamera *view, const int16_t anchor[3], unsigned index,
                                     const POLY_FT4 *p, int x, int y, int w, int h, const CVECTOR *next)
{
    SceneOverlay draw = { .corners = 4, .target_ship = index + 1, .anchor = {anchor[0], anchor[1], anchor[2]},
        .xy = {{x, y}, {x + w, y}, {x, y + h}, {x + w, y + h}} };
    ship_overlay_ft4_material(&draw, p);
    ship_overlay_ramp(&draw, next);
    ship_scene_overlay(&draw, view);
    if (ship_scene_classic_live)
        ship_scene_classic_patch(p, SCENE_PATCH_ANCHOR, ship_scene_overlay_count()-1);
}

#endif
