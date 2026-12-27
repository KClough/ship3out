/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "scene_overlay.h"

static void marker_stamp(ShipRenderer *ctx, const QuadTextureResource *texture, int32_t x,
                         int32_t y, int16_t dx, int16_t dy, CVECTOR color, bool semi,
                         const SceneEffectCamera *view, const int16_t anchor[3], unsigned index, const CVECTOR *next)
{
    int32_t width = (int16_t)texture->pixel_width, height = (int16_t)texture->pixel_height - 1;
    if (texture->header.component_0_or_depth == 0)
        width *= 4;
    x += dx;
    y += dy;
    int16_t xy[4][2] = {{x, y}, {x + width, y}, {x, y + height}, {x + width, y + height}};
    POLY_FT4 *p = (void *)ctx->packets;
    ship_effect_texture_quad(ctx, xy, 0, color, semi, texture);
    if (view) ship_overlay_stamp(view, anchor, index, p, dx, dy, width, height, next);
}

void ship_marker_sample(ShipMarkerSample *sample, const ShipMarkerEffects *state, const Ship *ships,
                        unsigned index, int32_t mode)
{
    const Ship *ship = &ships[index];
    *sample = (ShipMarkerSample){
        .position = {(uint32_t)ship->pos.vx - (uint32_t)(ship->up_axis[0] >> 4),
                     (uint32_t)ship->pos.vy - (uint32_t)(ship->up_axis[1] >> 4),
                     (uint32_t)ship->pos.vz - (uint32_t)(ship->up_axis[2] >> 4)},
        .textures = state->textures, .texture_base = state->texture_base,
        .index = index, .mode = mode, .energy = state->energy[index],
        .phase = mode == 1 ? state->phase[index] : 0, .phase_step = state->phase_step,
        .green = state->green, .blue = state->blue};
}

void ship_effect_marker(ShipEffects *ctx, const ShipMarkerSample *state)
{
    ShipRenderer *renderer = ctx->renderer;
    Gte *g = renderer->gte;
    const unsigned index = state->index;
    const int32_t mode = state->mode;
    const ViewObject *camera = ctx->camera->object;
    int32_t position[3] = {
        (uint32_t)state->position[0] + (uint32_t)camera->x,
        (uint32_t)state->position[1] + (uint32_t)camera->y,
        (uint32_t)state->position[2] + (uint32_t)camera->z};
    int32_t distance = gte_square_sum(g, position[0] >> 3, position[1] >> 3, position[2] >> 3, 0);
    if (distance > 0x80538f)
        return;
    ship_gte_vector(g, 0, position[0], position[1], position[2]);
    gte_execute(g, 0x4a180001);
    if (gte_read_ctrl(g, 31) & 0x80460000u)
        return;
    uint32_t packed = gte_read_data(g, 14);
    int32_t x = (int16_t)packed, y = (int16_t)(packed >> 16), top = y - 16;
    SceneEffectCamera projection;
    const SceneEffectCamera *view = NULL;
    const int16_t anchor[3] = {position[0], position[1], position[2]};
    if (ship_scene_on) {
        projection = ship_scene_effect_camera(g);
        view = &projection;
        ship_scene_overlay_check(view, anchor, packed, "pickup marker");
    }
    CVECTOR gray = {128, 128, 128, 0};
    marker_stamp(renderer, state->textures[state->texture_base + 4], x, y, 0, -16, gray, true, view, anchor, index, NULL);
    marker_stamp(renderer, state->textures[state->texture_base + 2], x, y, -12, -9, gray, true, view, anchor, index, NULL);
    int16_t shade = 0, later = 0;
    if (mode == 0)
        shade = 64;
    else if (mode == 1) {
        /* PAL 2X-8X: `later` is the next update's pulse, which the scene
         * ramps to (to be validated). */
        for (unsigned step = 0; step < 2; ++step) {
            const int16_t phase = (int16_t)(state->phase + (step ? state->phase_step : 0));
            int16_t value = (((int16_t)((rsin((uint32_t)(int32_t)phase << 8) >> 5) + 128) * 3) >> 2) + 64;
            if (value >= 256)
                value = 255;
            *(step ? &later : &shade) = value;
        }
    }
    const CVECTOR fill_next = {later, 0, 0, 0}, tint_next = {later, state->green, state->blue, 0};
    int32_t energy = state->energy,
            fill = energy < 101 ? (int32_t)(((uint32_t)100 - (uint32_t)energy) << 5) / 100 : 0;
    const QuadTextureResource *texture = state->textures[state->texture_base];
    if (fill) {
        POLY_FT4 *p = (void *)renderer->packets;
        renderer->packets += sizeof *p;
        setPolyFT4(p);
        setRGB0(p, shade, 0, 0);
        setXY4(p, x, top + 7, x + fill, top + 7, x, top + 12, x + fill, top + 12);
        p->u0 = p->u2 = texture->u_top_left[0];
        p->u1 = p->u3 = texture->u_top_left[0] + 1;
        p->v0 = p->v1 = texture->v_top_left[0];
        p->v2 = p->v3 = texture->v_top_right[0];
        p->clut = texture->header.component_2_or_clut;
        p->tpage = texture->header.component_1_or_tpage;
        ship_renderer_link(renderer->ot, p);
        if (view) ship_overlay_stamp(view, anchor, index, p, 0, -9, fill, 5, mode == 1 ? &fill_next : NULL);
    }
    CVECTOR tint = {shade, state->green, state->blue, 0};
    marker_stamp(renderer, texture, x, y, fill, -9, tint, false, view, anchor, index, mode == 1 ? &tint_next : NULL);
}
