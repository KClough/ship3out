/* Included by machine_main.c for the on-demand Remastered -> Classic picture.
 * Each run prepends to its OT bucket, so consume overlays in submission order.
 * Within a run GP0 commands are already in display order. */
#ifndef SHIP_GAME_FROZEN_PACKETS_H
#define SHIP_GAME_FROZEN_PACKETS_H

#include "gte_native.h"

static const SceneView *frozen_packet_view;
static unsigned frozen_overlay_index;
static bool frozen_field_pending;

static void frozen_packets_begin(const SceneView *view)
{
    frozen_packet_view = view;
    frozen_overlay_index = 0;
    frozen_field_pending = false;
}

typedef struct {
    SceneHeader head;
    uint32_t descriptor, gp0[12];
} FrozenPacket;

static void frozen_packet(FrozenPacket *p, unsigned stage, unsigned bucket, unsigned count, uint32_t patch)
{
    const size_t bytes = offsetof(FrozenPacket, gp0) + count * sizeof *p->gp0;
    p->head = (SceneHeader){SCENE_CLASSIC_RUN, bucket | (stage << 11), bytes};
    p->descriptor = patch | count;
    frozen_emit(p, bytes);
}

static uint32_t frozen_rgb(const uint8_t rgb[3])
{
    return rgb[0] | (uint32_t)rgb[1] << 8 | (uint32_t)rgb[2] << 16;
}

static uint32_t frozen_xy(int x, int y)
{
    return (uint16_t)x | (uint32_t)y << 16;
}

/* race_view_menu submits into bucket zero before the world. The last thing
 * linked in that group restores the whole page, even in a split-screen view.
 * Take the six immutable environment commands, not the live OT link. */
static void frozen_finish_field(void)
{
    if (!frozen_field_pending) return;
    const unsigned page = frozen_packet_view->clip[1] < 256;
    FrozenPacket p;
    memcpy(p.gp0, game.host->display.overlay[page].dr_env.code, 6 * sizeof *p.gp0);
    frozen_packet(&p, SCENE_CLASSIC_EARLY, SCENE_OVERLAY_FRONT, 6, 0);
    frozen_field_pending = false;
}

static void frozen_environment(const SceneView *view)
{
    frozen_finish_field();
    /* PutDrawEnv's aligned VRAM fill takes absolute coordinates, unlike
     * polygons. The frame mask follows the clear and precedes even the sky. */
    const int x = view->clip[0], y = view->clip[1], w = view->clip[2], h = view->clip[3];
    FrozenPacket p;
    uint32_t *out = p.gp0;
    *out++ = 0xe3000000u | x | (uint32_t)y << 10;
    *out++ = 0xe4000000u | (x + w - 1) | (uint32_t)(y + h - 1) << 10;
    *out++ = 0xe5000000u | (view->offset[0] & 0x7ff) | (uint32_t)(view->offset[1] & 0x7ff) << 11;
    *out++ = 0xe1000400u | getTPage(0, 0, 640, 0) | (view->screen ? game.host->display.dither_bits : 0);
    *out++ = 0xe2000000u;
    *out++ = 0xe6000000u;
    if (view->clear_on) {
        *out++ = 0x02000000u | frozen_rgb(view->clear);
        *out++ = frozen_xy(x, y);
        *out++ = frozen_xy(w, h);
    }
    *out++ = 0xe6000000u | (view->screen != 0);
    frozen_packet(&p, SCENE_CLASSIC_FINAL, SCENE_CLASSIC_BUCKETS - 1, out - p.gp0, 0);
}

static void frozen_overlay(const SceneOverlay *draw, const SceneEffectCamera *anchor)
{
    const bool field = draw->space & SCENE_OVERLAY_FIELD;
    if (field) frozen_field_pending = true;
    else frozen_finish_field();
    const unsigned stage = field ? SCENE_CLASSIC_EARLY :
        frozen_packet_view->screen ? SCENE_CLASSIC_MIDDLE : SCENE_CLASSIC_FINAL;
    const unsigned index = frozen_overlay_index++;
    const bool textured = draw->flags & SCENE_DRAW_TEXTURED;
    const bool semi = draw->flags & SCENE_DRAW_SEMI;
    /* The lightning backdrop is a G4, including when its colours coincide. */
    const bool gouraud = draw->bucket == SCENE_OVERLAY_BACK;
    uint32_t patch = 0;
    int x = 0, y = 0;
    if (anchor) {
        /* R has already scaled the indicator offsets. Project only the anchor,
         * using the captured effect camera, never the machine's GTE. */
        Gte g = {.ofx = anchor->geometry[0], .ofy = anchor->geometry[1], .h = anchor->screen};
        memcpy(g.rt, anchor->rotation, sizeof g.rt);
        memcpy(g.tr, anchor->translation, sizeof g.tr);
        ship_gte_vector(&g, 0, draw->anchor[0], draw->anchor[1], draw->anchor[2]);
        gte_execute(&g, SHIP_GTE_RTPS);
        x = g.sxy[2][0];
        y = g.sxy[2][1];
        if (draw->target_ship && textured) patch = (index << 16) | (SCENE_PATCH_ANCHOR << 8);
    } else if (draw->space & SCENE_OVERLAY_GAUGE) {
        patch = (index << 16) | (SCENE_PATCH_GAUGE << 8);
    }

    FrozenPacket p;
    uint32_t *out = p.gp0;
    /* Untextured primitives take their blend equation from GP0(E1), not
     * from the previous polygon. Screen dim/fade restore additive mode. */
    if (semi && !textured) *out++ = (field ? 0xe1000400u : 0xe1000600u) | draw->tpage;
    const uint32_t code = 0x20u | (gouraud ? 16 : 0) | (draw->corners == 4 ? 8 : 0) |
        (textured ? 4 : 0) | (semi ? 2 : 0) | !!(draw->space & SCENE_OVERLAY_RAW);
    *out++ = (code << 24) | frozen_rgb(draw->color[0]);
    for (unsigned k = 0; k < draw->corners; ++k) {
        if (k && gouraud) *out++ = frozen_rgb(draw->color[k]);
        *out++ = frozen_xy(x + draw->xy[k][0], y + draw->xy[k][1]);
        if (textured) {
            const uint32_t material = k == 0 ? draw->clut : k == 1 ? draw->tpage : 0;
            *out++ = draw->uv[k] | (material << 16);
        }
    }
    if (field && semi && !textured) *out++ = 0xe1000420u | game.host->display.dither_bits;
    frozen_packet(&p, stage, draw->bucket, out - p.gp0, patch);
}

static void frozen_digits(const SceneHudDigits *digits)
{
    frozen_finish_field();
    /* Classic's digit patch owns X advances and UVs, including speed carries,
     * and resolves the frozen motion sample before rasterization. Only the
     * material and vertical extent are fixed across glyphs. */
    const unsigned first = frozen_overlay_index++ * SCENE_HUD_DIGIT_LIMIT;
    const unsigned count = digits->format == SCENE_HUD_TIME ? 4 : digits->format == SCENE_HUD_FRACTION ? 2 :
                           digits->format == SCENE_HUD_LAP ? 7 : SCENE_HUD_DIGIT_LIMIT;
    const uint32_t top = frozen_xy(0, digits->y), bottom = frozen_xy(0, digits->y + digits->height);
    FrozenPacket p = {.gp0 = {0x2c808080u | ((uint32_t)(digits->flags & SCENE_DRAW_SEMI) << 24),
        top, (uint32_t)digits->clut << 16, top, (uint32_t)digits->tpage << 16, bottom, 0, bottom, 0}};
    for (unsigned i = 0; i < count; ++i)
        frozen_packet(&p, SCENE_CLASSIC_MIDDLE, SCENE_OVERLAY_FRONT, 9,
                      ((first + i) << 16) | (SCENE_PATCH_DIGIT << 8));
}

#endif
