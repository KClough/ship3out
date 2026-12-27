/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
#include "ship_geometry.h"
#include "gte_native.h"
#include "scene_effect.h"
#include <libgte.h>
#include "ship_abort.h"

static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }

#ifndef SHIP_NO_DISPLAY
static int32_t mul(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }

static POLY_FT4 *packet(ShipSpawnEffects *state, const ShipSpawnProjection *sample, unsigned slot, unsigned buffer)
{
    if (buffer > 2)
        abort(); /* retail indexes past the three retained packet copies */
    POLY_FT4 *out = &state->packets[sample->enabled][slot][buffer];
    setRGB0(out, sample->tint_rgb[0], sample->tint_rgb[1], sample->tint_rgb[2]);
    return out;
}

static void texture(POLY_FT4 *out, const QuadTextureResource *tex, int16_t count)
{
    out->u0 = tex->u_top_left[0];
    out->v0 = tex->v_top_left[0];
    out->u1 = tex->u_top_right[0];
    out->v1 = tex->v_top_right[0];
    out->u2 = tex->u_bottom_left[0];
    out->v2 = tex->v_bottom_left[0];
    out->u3 = tex->u_bottom_right[0];
    out->v3 = tex->v_bottom_right[0];
    out->tpage = getTPage(0, count, tex->pixel_x, tex->pixel_y);
    out->clut = tex->header.component_2_or_clut;
}

/* Upright quad: top edge at y, w wide and h tall from x. */
static void upright(POLY_FT4 *out, int32_t x, int32_t y, int32_t w, int32_t h)
{
    out->y0 = out->y1 = (int16_t)y;
    out->y2 = out->y3 = (int16_t)(y + h);
    out->x0 = out->x2 = (int16_t)x;
    out->x1 = out->x3 = (int16_t)(x + w);
}

/* Size adjustment: grows below depth 1024, shrinks by up to 48 beyond 4096. */
static int32_t distance_adjust(int32_t z)
{
    int32_t adjust = z < 1024 ? ((1024 - z) << 6) >> 10 : 0;
    if (z > 4096) {
        adjust = (z - 4096) >> 3;
        if (adjust > 48)
            adjust = 48;
        adjust = -adjust;
    }
    return adjust;
}
#endif

static bool spawn_project(Gte *g, ShipSpawnProjection *sample)
{
    const int32_t x = sample->anchor[0], y = sample->anchor[1], z = sample->anchor[2];
    if (ship_abs(x) > 32767 || ship_abs(z) > 32767) return false;
    ship_gte_vector(g, 0, x, y, z);
    gte_execute(g, SHIP_GTE_RTPS);
    if (gte_read_ctrl(g, 31) & 0x80460000) return false;
    if ((unsigned)sample->enabled > 2) return false;
    sample->depth = (int32_t)gte_read_data(g, 19);
    sample->sxy = gte_read_data(g, 14);
    return true;
}

static bool ship_effect_spawn_sample(Gte *g, const ViewObject *eye, SpawnRecord *record,
                                     const Ship *ships, uint32_t *random_state, ShipSpawnView *view, unsigned slot)
{
    if (record->life <= 0) return false;
    if (random_state) {
        ship_effect_spawn_step(record, random_state);
        if (record->kind > 0) --record->kind;
    }
    if (record->kind != 0) return false;
    if (random_state && --record->state <= 0 && --record->initial_duration == 0) {
        record->initial_duration = record->duration;
        --record->life;
    }
    int32_t x = add(record->x, eye->x), y = add(record->y, eye->y), z = add(record->z, eye->z);
    if (record->owner >= 0) {
        if (record->owner > 14) abort();
        const VECTOR *pos = &ships[record->owner].pos;
        x = add(x, pos->vx);
        y = add(y, pos->vy);
        z = add(z, pos->vz);
    }
    if (view) view->candidates |= 1u << slot;
    ShipSpawnProjection driving;
    ShipSpawnProjection *sample = view ? &view->slots[slot] : &driving;
    sample->anchor[0] = x;
    sample->anchor[1] = y;
    sample->anchor[2] = z;
    sample->enabled = record->enabled;
#ifndef SHIP_NO_DISPLAY
    if (view) {
        sample->count = record->count;
        sample->life = record->life;
        sample->size = record->size;
        if (!record->enabled) {
            for (unsigned i = 0; i < 3; ++i) sample->tint_rgb[i] = record->tint_rgb[i];
        } else {
            sample->tint_rgb[0] = sample->tint_rgb[1] = sample->tint_rgb[2] = (uint8_t)(record->scale >> 12);
            if (record->enabled == 1) sample->angle = record->angle;
        }
    }
#endif
    if (!spawn_project(g, sample)) return false;
    if (random_state) {
        record->x = add(record->x, record->a.vx);
        record->y = add(record->y, record->a.vy);
        record->z = add(record->z, record->a.vz);
    }
    return true;
}

void ship_effect_spawns_update(Gte *g, const ViewObject *eye, SpawnRecord records[4], const Ship *ships,
                                uint32_t *random_state, ShipSpawnView *view)
{
    if (view) view->candidates = view->visible = 0;
    for (unsigned slot = 0; slot < 4; ++slot)
        if (ship_effect_spawn_sample(g, eye, &records[slot], ships, random_state, view, slot) && view)
            view->visible |= 1u << slot;
}

/* Reuse pre-advance positions, including particles outside the driver's frustum. */
void ship_effect_spawns_reproject(Gte *g, const ViewObject *source, const ViewObject *eye, ShipSpawnView *view)
{
    view->visible = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (!(view->candidates & (1u << i))) continue;
        ShipSpawnProjection *sample = &view->slots[i];
        sample->anchor[0] = (uint32_t)sample->anchor[0] + (uint32_t)eye->x - (uint32_t)source->x;
        sample->anchor[1] = (uint32_t)sample->anchor[1] + (uint32_t)eye->y - (uint32_t)source->y;
        sample->anchor[2] = (uint32_t)sample->anchor[2] + (uint32_t)eye->z - (uint32_t)source->z;
        if (spawn_project(g, sample)) view->visible |= 1u << i;
    }
}

#ifndef SHIP_NO_DISPLAY
void ship_effect_spawns(ShipEffects *ctx, ShipSpawnEffects *state, const ShipSpawnFrame *frame,
                         const ShipSpawnView *view)
{
    static const int32_t fade_scales[8] = {1966, 2826, 3358, 3686, 3891, 4014, 4014, 4096};
    Gte *g = ctx->renderer->gte;
    for (unsigned slot = 0; slot < 4; ++slot) {
        if (!(view->visible & (1u << slot))) continue;
        const ShipSpawnProjection *sample = &view->slots[slot];
        int32_t image = sample->life;
        const uint32_t sxy = sample->sxy;
        const int32_t depth = sample->depth;
        const bool observe = ship_scene_on && !ship_scene_classic;
        SceneEffect draw;
        const POLY_FT4 *material = NULL;
        const int32_t *anchor = sample->anchor;
        int32_t sx = (int16_t)sxy, sy = (int16_t)(sxy >> 16);
        if (sample->enabled == 0) {
            if (image > 15)
                abort(); /* retail reads past the sixteen frame textures */
            const int32_t adjust = depth < 1024 ? ((1024 - depth) << 7) >> 10 : 0;
            const int32_t scale = mul(adjust + 64, sample->size), h = scale >> 12;
            const int32_t w = mul(h, frame->aspect) / 160;
            POLY_FT4 *out = packet(state, sample, slot, frame->buffer);
            upright(out, sx - (w >> 1), sy - (scale >> 13), w, h);
            texture(out, frame->frames[image], sample->count);
            ship_renderer_link(&ctx->renderer->ot[depth >> 6], out);
            if (observe) {
                draw = ship_scene_effect_rect(anchor, -(w >> 1), -(scale >> 13), w, h);
                material = out;
            }
        }
        if (sample->enabled == 2) {
            if (image >= 8)
                image = 7;
            const int32_t factor = mul(distance_adjust(depth) + 64, fade_scales[7 - image]) >> 12;
            const int32_t scale = mul(factor, sample->size), h = scale >> 12;
            const int32_t w = mul(h, frame->aspect) / 160;
            POLY_FT4 *out = packet(state, sample, slot, frame->buffer);
            upright(out, sx - (w >> 1), sy - (scale >> 13), w, h);
            texture(out, frame->fades[image], sample->count);
            ship_renderer_link(&ctx->renderer->ot[depth >> 6], out);
            if (observe) {
                draw = ship_scene_effect_rect(anchor, -(w >> 1), -(scale >> 13), w, h);
                material = out;
            }
        }
        if (sample->enabled == 1) {
            const int32_t scale = mul(distance_adjust(depth) + 128, sample->size), h = scale >> 12;
            const int32_t w = mul(h, frame->aspect) / 160;
            sy -= scale >> 13;
            sx -= w >> 1;
            POLY_FT4 *out = packet(state, sample, slot, frame->buffer);
            static const int32_t turns[4] = {0, 0x400, 0xc00, 0x800};
            int16_t *corners[4][2] = {{&out->x0, &out->y0}, {&out->x1, &out->y1}, {&out->x2, &out->y2},
                                      {&out->x3, &out->y3}};
            if (observe) {
                draw = (SceneEffect){ .kind = SCENE_EFFECT_PIXELS, .corners = 4,
                    .sprite.anchor = {anchor[0], anchor[1], anchor[2]} };
                material = out;
            }
            for (unsigned corner = 0; corner < 4; ++corner) {
                const int32_t angle = add(sample->angle, turns[corner]);
                const int32_t c = rcos(angle);
                const int32_t s = rsin(angle);
                const int32_t dx = (mul(w, c) >> 12) - (mul(h, s) >> 12);
                const int32_t dy = (mul(w, s) >> 12) + (mul(h, c) >> 12);
                *corners[corner][0] = (int16_t)(sx + dx);
                *corners[corner][1] = (int16_t)(sy + dy);
                if (observe) {
                    draw.sprite.offset[corner][0] = dx - (w >> 1);
                    draw.sprite.offset[corner][1] = dy - (scale >> 13);
                }
            }
            texture(out, frame->spark, sample->count);
            ship_renderer_link(&ctx->renderer->ot[depth >> 6], out);
        }
        if (material) {
            ship_scene_effect_ft4(&draw, material);
            ship_scene_effect_gte(g, &draw, &sxy, "spawn sprite");
        }
    }
}
#endif
