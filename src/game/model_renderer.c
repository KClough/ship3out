#include "renderer_ops.h"
#include "asset.h"
#include "billboard_shape.h"
#include "wipe/scene.h"
#include "wipe/model_record.h"
#if defined(SHIP_PSX) || defined(SHIP_DS_PACKED)
#include "../psx/include/scenery.h"
#endif

#include <string.h>

static uint32_t model_native_word(const uint8_t *p)
{
    uint32_t value;
    memcpy(&value, p, sizeof value);
    return value;
}

static uint16_t model_native_half(const uint8_t *p)
{
    uint16_t value;
    memcpy(&value, p, sizeof value);
    return value;
}

static const uint8_t color_offsets[9] = {0,8,20,8,20,8,16,8,20};

static SceneModelFace model_face(const uint8_t *record, const uint8_t *next, const uint8_t *fade,
                                 const ShipModelSettings *settings)
{
    const unsigned kind = record[0];
    const bool textured = !(kind & 1), gouraud = kind >= 5;
    SceneModelFace face = { .corners = kind == 3 || kind == 4 || kind >= 7 ? 4 : 3,
        .flags = (textured ? SCENE_DRAW_TEXTURED : 0) | (record[1] & 4 ? SCENE_DRAW_SEMI : 0) };
    if (textured) {
        face.clut = ship_asset_u16(record + (kind == 6 ? 10 : 4));
        face.tpage = ship_asset_u16(record + (kind == 6 ? 2 : 6));
    }
    for (unsigned i = 0; i < face.corners; i++) {
        face.indices[i] = record[ship_model_indices[kind] + i];
        if (textured) face.uv[i] = ship_asset_u16(record + (kind == 6 ? 4 : 8) + 2 * i);
        const uint32_t rgb = settings->override_color && !gouraud ? settings->color
            : ship_asset_u32(record + color_offsets[kind] + 4 * (gouraud ? i : 0));
        face.color[i][0] = rgb;
        face.color[i][1] = rgb >> 8;
        face.color[i][2] = rgb >> 16;
    }
    const ShipModelLater *later = settings->later;
    if (!later) return face;
    /* A gouraud face ramps when every corner moves by the same amount. */
    const uint32_t now = face.color[0][0] | (uint32_t)face.color[0][1] << 8 | (uint32_t)face.color[0][2] << 16;
    const uint32_t then = !gouraud && settings->override_color ? later->color
        : next ? ship_asset_u32(next + color_offsets[kind]) | 1u << 24 : 0;
    bool uniform = true;
    for (unsigned k = 1; gouraud && next && k < face.corners; k++) {
        const uint32_t at = ship_asset_u32(next + color_offsets[kind] + 4 * k);
        for (unsigned a = 0; a < 3; a++)
            uniform &= (int)(uint8_t)(at >> 8 * a) - face.color[k][a] ==
                       (int)(uint8_t)(then >> 8 * a) - face.color[0][a];
    }
    if ((then & 1u << 24) && uniform && ((then ^ now) & 0xffffffu)) {
        face.flags |= SCENE_DRAW_RAMP;
        for (unsigned a = 0; a < 3; a++) face.next_rgb[a] = (uint8_t)(then >> 8 * a);
    }
    if (textured && later->done < later->total && (fade ? fade[0] == kind : kind == 2 || kind == 4)) {
        bool shifted = true;
        if (fade) {
            face.next_clut = ship_asset_u16(fade + (kind == 6 ? 10 : 4));
            face.next_tpage = ship_asset_u16(fade + (kind == 6 ? 2 : 6));
            /* Retargeted frames move every corner's UVs by one offset. */
            const uint8_t *uv = record + (kind == 6 ? 4 : 8), *next_uv = fade + (kind == 6 ? 4 : 8);
            face.next_shift[0] = (uint8_t)(next_uv[0] - uv[0]);
            face.next_shift[1] = (uint8_t)(next_uv[1] - uv[1]);
            for (unsigned i = 0; i < 2u * face.corners; i++)
                shifted &= (uint8_t)(next_uv[i] - uv[i]) == face.next_shift[i & 1];
        } else {
            face.next_tpage = later->stamp_tpage;
            face.next_clut = later->stamp_clut;
        }
        if (shifted && (face.next_clut != face.clut || face.next_tpage != face.tpage ||
                        face.next_shift[0] || face.next_shift[1])) {
            face.flags |= SCENE_DRAW_FADE;
            face.done = later->done;
            face.total = later->total;
        }
    }
    return face;
}

void ship_renderer_model_faces(const uint8_t *record, unsigned count, const ShipModelSettings *settings)
{
    const uint8_t *next = settings->later ? settings->later->records : NULL;
    const uint8_t *fade = settings->later ? settings->later->fade : NULL;
    for (unsigned i = 0; i < count; i++) {
        const unsigned kind = record[0];
        if (!kind || kind > 8) break;
        SceneModelFace face = model_face(record, next, fade, settings);
        if (record[1] & 1) face.flags |= SCENE_DRAW_CULL;
        settings->observe(&face, NULL);
        record += ship_model_stride[kind];
        if (next) next += ship_model_stride[kind];
        if (fade) fade += ship_model_stride[kind];
    }
}

#ifdef SHIP_DS3D
/* Nintendo DS: the model goes to the DS geometry engine whole. The faces are
 * read and sent when the ordering table is drawn, so the job keeps what the
 * GTE held now; vertices and records are resident assets. */
#include "../ds3d.h"
#include "hw_cull.h"

uint32_t ds3d_scenery_revision;

typedef struct {
    Ds3dJob job;
    const int16_t (*vertices)[6];
    const uint8_t *records;
    int32_t count;
    uint32_t vertex_bytes, vertex_sum;
    uint32_t color;
    int16_t rt[3][3], zsf4;
    int32_t t[3], ofx, ofy;
    uint16_t h;
    bool override_color;
#ifdef SHIP_DS_PACKED
    bool scenery;
#endif
} ModelJob;

typedef struct { OT_TYPE head; uint32_t words[2]; ModelJob job; } ModelPacket;

#ifdef DS3D_TIMING
uint32_t ship_t_mbegin, ship_t_mcall;
#endif
SHIP_HOT static void model_job_draw(const Ds3dJob *base)
{
    const ModelJob *job = (const ModelJob *)base;
#ifdef DS3D_TIMING
    extern uint32_t ds3d_now(void), ship_t_mbegin, ship_t_mcall;
    const uint32_t t0 = ds3d_now();
#endif
    ds3d_hw_begin(job->rt, job->t, job->h, job->ofx, job->ofy, job->zsf4);
#ifdef DS3D_TIMING
    const uint32_t t1 = ds3d_now();
    ship_t_mbegin += t1 - t0;
#endif
    uint32_t variant = job->override_color ? (job->color & 0xFFFFFFu) | 0x80000000u : 0;
#ifdef SHIP_DS_PACKED
    if (job->scenery) variant |= 0x40000000u;
#endif
    const bool hit = ds3d_list_call(job->records, job->vertices, job->vertex_bytes, job->vertex_sum, variant);
#ifdef DS3D_TIMING
    ship_t_mcall += ds3d_now() - t1;
#endif
    if (hit) return;
    ds3d_list_record();
    const uint8_t *record = job->records;
    for (int32_t remaining = job->count; remaining > 0; --remaining) {
        const unsigned kind = record[0], flags = record[1];
        if (!kind || kind > 8) break;
        const bool textured = !(kind & 1), gouraud = kind >= 5;
        const unsigned corners = kind == 3 || kind == 4 || kind >= 7 ? 4 : 3;
        const uint8_t *indices = record + ship_model_indices[kind];
#ifdef SHIP_DS_PACKED
        const PsxMaterial *material = NULL;
        const uint16_t *colors = NULL;
        if (job->scenery) {
            indices = record + 4;
            if (textured) material = &psx_materials[ship_asset_u16(record + 2)];
            if (gouraud) {
                /* Shared colour IDs follow the paired vertex table and
                 * precede the first face; other faces carry inline IDs. */
                colors = flags & PSX_VERTEX_COLORS
                    ? (const uint16_t *)job->records - job->vertex_bytes / 6
                    : (const uint16_t *)(record + 8);
            }
        }
#endif
        Ds3dHwVertex v[4];
        for (unsigned i = 0; i < corners; ++i) {
            const unsigned at = indices[i];
            const int16_t *pair = job->vertices[at / 2];
            if (at & 1) { v[i].x = pair[4]; v[i].y = pair[5]; v[i].z = pair[3]; }
            else { v[i].x = pair[0]; v[i].y = pair[1]; v[i].z = pair[2]; }
            if (!i || gouraud) {
                const uint32_t rgb = job->override_color && !gouraud ? job->color
#ifdef SHIP_DS_PACKED
                    : colors ? psx_colors[colors[flags & PSX_VERTEX_COLORS ? at : i]]
                    : job->scenery ? ship_asset_u32(record + 8)
#endif
                    : ship_asset_u32(record + color_offsets[kind] + 4 * i);
                v[i].r = (uint8_t)rgb; v[i].g = (uint8_t)(rgb >> 8); v[i].b = (uint8_t)(rgb >> 16);
            }
            if (textured) {
                const uint16_t uv =
#ifdef SHIP_DS_PACKED
                    material ? material->uv[i] :
#endif
                    ship_asset_u16(record + (kind == 6 ? 4 : 8) + 2 * i);
                v[i].u = (uint8_t)uv; v[i].v = (uint8_t)(uv >> 8);
            }
        }
        unsigned page = 0, clut = 0;
#ifdef SHIP_DS_PACKED
        if (material) {
            clut = material->clut;
            page = material->page;
        } else
#endif
        if (textured) {
            clut = ship_asset_u16(record + (kind == 6 ? 10 : 4));
            page = ship_asset_u16(record + (kind == 6 ? 2 : 6));
        }
        ds3d_hw_face(v, (int)corners, (textured ? DS3D_TEXTURED : 0) | (gouraud ? DS3D_GOURAUD : 0) |
                     (flags & 4 ? DS3D_SEMI : 0) | (flags & 1 ? DS3D_CULL : 0), page, clut);
#ifdef SHIP_DS_PACKED
        if (job->scenery) record += psx_face_bytes(kind, flags);
        else
#endif
            record += ship_model_stride[kind];
    }
#ifdef SHIP_DS_PACKED
    /* The course revision covers the packed faces as well as their vertices. */
    if (job->scenery) record = job->records;
#endif
    ds3d_list_finish(job->records, record, job->vertices, job->vertex_bytes, job->vertex_sum, variant);
}

/* A model's bounds, kept by its vertex array. */
static void model_bounds_scan(const ShipModel *model, int16_t lo[3], int16_t hi[3])
{
    lo[0] = lo[1] = lo[2] = INT16_MAX;
    hi[0] = hi[1] = hi[2] = INT16_MIN;
    for (unsigned i = 0; i < model->vertex_count; ++i) {
        const int16_t *pair = model->vertices[i / 2];
        const int16_t x = (i & 1) ? pair[4] : pair[0], y = (i & 1) ? pair[5] : pair[1], z = (i & 1) ? pair[3] : pair[2];
        if (x < lo[0]) lo[0] = x;
        if (x > hi[0]) hi[0] = x;
        if (y < lo[1]) lo[1] = y;
        if (y > hi[1]) hi[1] = y;
        if (z < lo[2]) lo[2] = z;
        if (z > hi[2]) hi[2] = z;
    }
}

typedef struct { const void *vertices; uint32_t count, sum; int16_t lo[3], hi[3]; } ModelBox;
#ifdef DS3D_TIMING
unsigned ship_box_hits, ship_box_misses, ship_box_wrong;
#endif
/* Some models move their vertices, so an entry is checked by a checksum of
 * the vertex array, which is far cheaper than finding the bounds again; the
 * checksum also serves the display list. */
SHIP_HOT static uint32_t model_bounds(const ShipModel *model, int16_t lo[3], int16_t hi[3], bool scenery)
{
    static ModelBox boxes[128];
    const unsigned n = model->vertex_count;
    const uint32_t sum = scenery ? ds3d_scenery_revision : ds3d_sum(model->vertices, (n + 1) / 2 * 12);
    const uint32_t key = scenery ? n | 0x80000000u : n;
    static HwBoundsIndex index;
    ModelBox *b = &boxes[hw_bounds_slot(&index, model->vertices)];
    if (b->vertices == model->vertices && b->count == key && b->sum == sum) {
        memcpy(lo, b->lo, 6); memcpy(hi, b->hi, 6);
#ifdef DS3D_TIMING
        ++ship_box_hits;
        int16_t l2[3], h2[3];
        model_bounds_scan(model, l2, h2);
        if (memcmp(l2, lo, 6) || memcmp(h2, hi, 6)) ++ship_box_wrong;
#endif
        return sum;
    }
#ifdef DS3D_TIMING
    ++ship_box_misses;
#endif
    model_bounds_scan(model, lo, hi);
    b->vertices = model->vertices; b->count = key; b->sum = sum;
    memcpy(b->lo, lo, 6); memcpy(b->hi, hi, 6);
    return sum;
}

SHIP_HOT static int32_t model_hw(ShipRenderer *ctx, const ShipModel *model, const ShipModelSettings *settings)
{
    Gte *g = ctx->gte;
    if (model->matrix) {
        for (unsigned i = 0; i < 3; ++i) gte_write_ctrl(g, 5 + i, model->matrix->translation[i]);
        for (unsigned i = 0; i < 5; ++i) gte_write_ctrl(g, i, model->matrix->rotation[i]);
    }
    if (!model->vertex_count || !model->primitive_count) return 0;
    /* View space in full units: a track model's vertices are offset and
     * halved before the GTE sees them, so its view is doubled back here,
     * with the offset folded into the translation. */
    int64_t t[3];
    for (unsigned r = 0; r < 3; ++r) {
        t[r] = g->tr[r];
        if (settings->track_space) {
            int64_t m = 0;
            for (unsigned c = 0; c < 3; ++c) m += (int64_t)g->rt[r][c] * settings->translation[c];
            t[r] = 2 * t[r] + (m >> 12);
        }
    }
    /* Bounds, for the whole-model rejection the per-vertex test did. */
    int16_t lo[3], hi[3];
    const uint32_t vertex_sum = model_bounds(model, lo, hi, settings->track_space);
    const int32_t box_lo[3] = {lo[0], lo[1], lo[2]}, box_hi[3] = {hi[0], hi[1], hi[2]};
    HwCullDepth d;
    if (hw_cull_box(g, t, box_lo, box_hi, 128, ctx->width, ctx->height, &d)) return model->primitives[0];
    const int64_t zsum = d.zsum, zmax = d.zmax;
    if (settings->reject_depth_wrap && zmax > UINT16_MAX) return model->primitives[0];
    ModelPacket *packet = (ModelPacket *)(void *)ctx->packets;
    ctx->packets += sizeof *packet;
    packet->head.len = 2;
    packet->words[0] = 0xEF000000u;
    packet->words[1] = (uint32_t)(uintptr_t)&packet->job;
    ModelJob *job = &packet->job;
    job->job.draw = model_job_draw;
    job->vertices = (const int16_t (*)[6])model->vertices;
    job->records = model->primitives;
    job->count = model->primitive_count;
    job->vertex_bytes = (model->vertex_count + 1) / 2 * 12;
    job->vertex_sum = vertex_sum;
    memcpy(job->rt, g->rt, sizeof job->rt);
    for (unsigned r = 0; r < 3; ++r) job->t[r] = (int32_t)t[r];
    job->h = g->h; job->ofx = g->ofx; job->ofy = g->ofy; job->zsf4 = g->zsf4;
    job->color = settings->color;
    job->override_color = settings->override_color;
#ifdef SHIP_DS_PACKED
    job->scenery = settings->track_space;
#endif
    /* Placed in the table by its middle, as a face would be by its own. */
    const int64_t mid = (zsum >> 3) < 0 ? 0 : (zsum >> 3);
    int64_t slot = settings->depth_bias + (((int64_t)g->zsf4 * 4 * mid) >> 12 >> 6);
    if (slot > 1073) slot = 1073;
    if (slot < 0) slot = 0;
    ship_renderer_link(&ctx->ot[slot], packet);
    return 0;
}
#endif

typedef struct SceneryTables SceneryTables;
#ifdef SHIP_PSX
struct SceneryTables {
    const ShipModel *model;
    const PsxMaterial *materials;
    const u32 *colors;
    ShipOrderingTag *buckets;
};

static inline const u16 *scenery_vertex_colors(const ShipModel *model)
{
    /* Colour IDs immediately precede the faces, padded like paired XYZ. */
    return (const u16 *)model->primitives - ((model->vertex_count + 1) & ~1u);
}
#endif

static inline __attribute__((always_inline)) void emit_model_packet(
    ShipRenderer *ctx, const ShipModelSettings *settings, const uint8_t *record,
    unsigned kind, unsigned attributes, uint32_t xy0, uint32_t xy1, uint32_t xy2,
    const ShipModelVertex *d, const SceneryTables *packed, uint32_t indices)
{
    const unsigned flags = (uint8_t)attributes;
    static const uint8_t codes[9] = {0,0x20,0x24,0x28,0x2c,0x30,0x34,0x38,0x3c};
    static const uint8_t lengths[9] = {0,4,7,5,9,6,9,8,12};
    static const size_t sizes[9] = {0,sizeof(POLY_F3),sizeof(POLY_FT3),sizeof(POLY_F4),
        sizeof(POLY_FT4),sizeof(POLY_G3),sizeof(POLY_GT3),sizeof(POLY_G4),sizeof(POLY_GT4)};
    const bool textured = !(kind & 1), gouraud = kind >= 5, quad = (kind - 1) & 2;
    ShipOrderingTag *packet = (ShipOrderingTag *)ctx->packets;
    /* XY always starts at word 1. Successive corners add one
     * colour for Gouraud and one UV word for textured faces. */
    ShipPacketWord *payload = (ShipPacketWord *)(ctx->packets + offsetof(POLY_F3, r0));
    const unsigned stride = 1 + gouraud + textured;
    uint32_t color;
#ifndef SHIP_PSX
    (void)packed;
    (void)indices;
#else
    if (packed) {
        if (!gouraud) {
            color = ((const u32 *)record)[2];
        } else {
            unsigned a, b, c, last = 0;
            if (textured && (flags & PSX_VERTEX_COLORS)) {
                const u16 *ids = scenery_vertex_colors(packed->model);
                a = ids[indices & 255];
                b = ids[(indices >> 8) & 255];
                c = ids[(indices >> 16) & 255];
                if (quad) last = ids[indices >> 24];
            } else {
                const u32 *pairs = (const u32 *)(record + 8);
                const u32 ab = pairs[0], cd = pairs[1];
                a = (u16)ab;
                b = ab >> 16;
                c = (u16)cd;
                if (quad) last = cd >> 16;
            }
            color = packed->colors[a];
            payload[stride].word = packed->colors[b];
            payload[2 * stride].word = packed->colors[c];
            if (quad) payload[3 * stride].word = packed->colors[last];
        }
    } else
#endif
    {
        const uint8_t *colors = record + color_offsets[kind];
        color = !gouraud && settings->override_color ? settings->color : ship_asset_u32(colors);
        if (gouraud) {
            payload[stride].word = ship_asset_u32(colors + 4);
            payload[2 * stride].word = ship_asset_u32(colors + 8);
            if (quad) payload[3 * stride].word = ship_asset_u32(colors + 12);
        }
    }
    payload[0].word = (color & 0xffffffu) | ((uint32_t)(codes[kind] | ((flags & 4) >> 1)) << 24);
    payload[1].word = xy0;
    payload[stride + 1].word = xy1;
    payload[2 * stride + 1].word = xy2;
    if (quad) payload[3 * stride + 1].word = d->sxy;
    if (textured) {
#ifdef SHIP_PSX
        if (packed) {
            const PsxMaterial *m = &packed->materials[attributes >> 8];
            const uint32_t uv0 = m->packet[0], uv1 = m->packet[1], uv23 = m->packet[2];
            payload[2].word = uv0;
            payload[stride + 2].word = uv1;
            payload[2 * stride + 2].uv = uv23;
            if (quad) payload[3 * stride + 2].uv = uv23 >> 16;
        } else
#endif
        {
            /* GT3 interleaves the page and palette with the UV words. */
            const uint32_t uv01 = ship_asset_u32(record + (kind == 6 ? 4 : 8));
            const uint32_t uv23 = ship_asset_u32(record + (kind == 6 ? 8 : 12));
            const uint32_t texture = kind == 6 ? ship_asset_u32(record) : ship_asset_u32(record + 4);
            payload[2].uv = uv01;
            payload[2].texture = kind == 6 ? uv23 >> 16 : (uint16_t)texture;
            payload[stride + 2].uv = uv01 >> 16;
            payload[stride + 2].texture = texture >> 16;
            payload[2 * stride + 2].uv = uv23;
            if (quad) payload[3 * stride + 2].uv = uv23 >> 16;
        }
    }
    const unsigned depth = gte_read_data(ctx->gte, 7) >> 6;
    ShipOrderingTag *bucket;
#ifdef SHIP_PSX
    if (packed) bucket = &packed->buckets[depth];
    else
#endif
        bucket = &ctx->ot[settings->depth_bias + depth];
    link_packet(bucket, packet, lengths[kind], false);
    ctx->packets = (uint8_t *)packet + sizes[kind];
}

static inline __attribute__((always_inline)) unsigned advance_projection(
    Gte *g, ShipModelVertex *out, uint32_t next_xy, uint32_t next_z, bool track, int width, int height)
{
    uint32_t depth;
    const uint32_t xy = next_projection(g, next_xy, next_z, &depth);
    const unsigned outside = ship_vertex_outside(width, height, (int16_t)xy, (int16_t)(xy >> 16));
    out->sxy = xy;
    out->depth_flags = (uint16_t)(depth << track) | (outside << 16);
    return outside;
}

static inline __attribute__((always_inline)) unsigned project_pairs(
    ShipRenderer *ctx, ShipModelVertex *out, const int16_t (*pair)[6],
    unsigned count, const ShipModelSettings *settings, bool track)
{
    Gte *g = ctx->gte;
    const uint32_t tx = track ? settings->translation[0] : 0;
    const uint32_t ty = track ? settings->translation[1] : 0;
    const uint32_t tz = track ? settings->translation[2] : 0;
    const int width = ctx->width, height = ctx->height;
    unsigned common = 15;
    if (count < 2) return common;
    ShipModelVertex *first_out = out;
    for (; count >= 2; count -= 2, ++pair, out += 2) {
        /* The previous pair's second vertex is pending until we feed
         * this pair's first vertex. Preserve the original FIFO order. */
        uint32_t first, zz, second;
        load_model_pair(*pair, &first, &zz, &second);
        const int16_t x0 = first, y0 = first >> 16, z0 = zz;
        const int16_t x1 = second, y1 = second >> 16, z1 = zz >> 16;
        const uint32_t xy0 = track ? (uint16_t)((int32_t)(x0 + tx) >> 1) |
            ((uint32_t)((int32_t)(y0 + ty) >> 1) << 16) : first;
        /* VZ0 consumes only the low halfword. next_projection narrows
         * for the software GTE; hardware does it on the register write. */
        const uint32_t vz0 = track ? (uint32_t)((int32_t)(z0 + tz) >> 1) : zz;
        if (out == first_out) {
            gte_write_data(g, 0, xy0);
            gte_write_data(g, 1, (uint16_t)vz0);
            gte_execute(g, SHIP_GTE_RTPS);
        } else {
            common &= advance_projection(g, out - 1, xy0, vz0, track, width, height);
        }
        const uint32_t xy = (uint16_t)((int32_t)(x1 + tx) >> track) |
                            ((uint32_t)((int32_t)(y1 + ty) >> track) << 16);
        const uint32_t z = (int32_t)(z1 + tz) >> track;
        common &= advance_projection(g, out, xy, z, track, width, height);
    }
    /* Drain the last odd vertex without projecting another pair. */
    uint32_t depth;
    out[-1].sxy = projection_result(g, &depth);
    out[-1].depth = depth << track;
    out[-1].outside = ship_vertex_outside(width, height, out[-1].sx, out[-1].sy);
    common &= out[-1].outside;
    return common;
}

static void clip_model_face(ShipRenderer *ctx, const ShipModel *model,
                            const ShipModelSettings *settings, const uint8_t *record)
{
    ShipClipInput *clip = ctx->clip;
    const unsigned kind = record[0], flags = record[1];
    bool textured = !(kind & 1), gouraud = kind >= 5;
    const bool quad = (kind - 1) & 2;
    const unsigned corners = quad ? 4 : 3;
    clip->vertices = model->vertices;
    clip->attributes = textured | (gouraud << 1);
    clip->flags = flags;
    clip->count = corners;
#ifdef SHIP_PSX
    if (settings->track_space) {
        const u16 *ids = (const u16 *)record;
        clip->flags &= ~PSX_VERTEX_COLORS;
        memcpy(clip->indices, record + 4, 4);
        if (gouraud) {
            const u16 *table = flags & PSX_VERTEX_COLORS ? scenery_vertex_colors(model) : NULL;
            for (unsigned i = 0; i < corners; ++i) {
                unsigned id = table ? table[record[4 + i]] : ids[4 + i];
                memcpy(&clip->colors[i], &psx_colors[id], 4);
            }
        } else {
            memcpy(clip->colors, record + 8, 4);
        }
        if (textured) {
            const PsxMaterial *m = &psx_materials[ids[1]];
            clip->clut = m->packet[0] >> 16;
            clip->tpage = m->packet[1] >> 16;
            clip->uv[0].packed = m->packet[0];
            clip->uv[1].packed = m->packet[1];
            if (kind == 6) {
                clip->uv[2].packed = m->uv[2];
                clip->uv[3].packed = clip->clut;
            } else
                memcpy(clip->uv + 2, m->uv + 2, 4);
        }
        ship_renderer_clip(ctx);
        return;
    }
#endif
    memcpy(clip->indices, record + ship_model_indices[kind], 4);
    for (unsigned i = 0; i < (gouraud ? corners : 1); ++i) {
        uint32_t color = settings->override_color && !gouraud ? settings->color & 0xffffffu :
            ship_asset_u32(record + color_offsets[kind] + 4 * i);
        memcpy(&clip->colors[i], &color, 4);
    }
    if (textured) {
        clip->clut = ship_asset_u16(record + (kind == 6 ? 10 : 4));
        clip->tpage = ship_asset_u16(record + (kind == 6 ? 2 : 6));
        memcpy(clip->uv, record + (kind == 6 ? 4 : 8), 8);
    }
    ship_renderer_clip(ctx);
}

static void observe_model_face(const ShipModelSettings *settings, const uint8_t *record,
                               const ShipModelVertex *workspace, bool near, const uint8_t *before)
{
    const unsigned kind = record[0];
    bool textured = !(kind & 1), gouraud = kind >= 5;
    const bool quad = (kind - 1) & 2;
    const unsigned corners = quad ? 4 : 3;
    const uint8_t *indices = record + ship_model_indices[kind];
    const SceneModelFace face = model_face(record, NULL, NULL, settings);
    uint32_t xy[4];
    const uint8_t *at = before + offsetof(POLY_F3, r0);
    for (unsigned i = 0; i < corners; i++) {
        at += (!i || gouraud) ? 4 : 0;
        memcpy(&xy[i], near ? (const void *)&workspace[indices[i]] : at, sizeof xy[i]);
        at += textured ? 8 : 4;
    }
    settings->observe(&face, xy);
}

/* Specialize the whole direct path, not just the final packet stores. */
static inline __attribute__((always_inline)) void render_model_face(
    ShipRenderer *ctx, const ShipModel *model, const ShipModelSettings *settings,
    const ShipModelVertex *workspace, const uint8_t *record, unsigned kind, unsigned attributes,
    unsigned near_limit, const SceneryTables *packed)
{
    Gte *g = ctx->gte;
    const bool textured = !(kind & 1);
    const bool quad = (kind - 1) & 2;
    const unsigned corners = quad ? 4 : 3;
    const uint32_t indices = ship_asset_u32(record + (packed ? 4 : ship_model_indices[kind]));
    const ShipModelVertex *a = &workspace[indices & 255];
    const ShipModelVertex *b = &workspace[(indices >> 8) & 255];
    const ShipModelVertex *c = &workspace[(indices >> 16) & 255];
    const ShipModelVertex *d = quad ? &workspace[indices >> 24] : NULL;
    const uint32_t xy0 = a->sxy, xy1 = b->sxy, xy2 = c->sxy;
    /* Load depth and clip bits together, including on large models
     * whose transformed vertices live outside the scratchpad. */
    uint32_t za, zb;
    start_face(g, xy0, xy1, xy2, a, b, &za, &zb);
    const uint32_t zc = c->depth_flags;
    const uint32_t zd = quad ? d->depth_flags : UINT32_MAX;
    if ((za & zb & zc & zd) >> 16) return;
    const uint8_t *before = RENDERER_OBSERVE && settings->verify_projection ? ctx->packets : NULL;
    const unsigned z0 = (uint16_t)za, z1 = (uint16_t)zb, z2 = (uint16_t)zc;
    /* A 16-bit depth below the limit sets bit 31 on subtraction.
     * Combining comparisons directly makes MIPS GCC branch for min(). */
    unsigned distances = (z0 - near_limit) | (z1 - near_limit) | (z2 - near_limit);
    const unsigned z3 = (uint16_t)zd;
    if (quad) distances |= z3 - near_limit;
    /* The zero-limit specialization is hardware-only. SZ0..3 latch
     * the low halfwords, so it can also omit the four explicit masks. */
    if (near_limit) load_face_depth(g, quad, z0, z1, z2, z3);
    else load_face_depth(g, quad, za, zb, zc, zd);
    const bool near = distances >> 31;
    if (near) {
        clip_model_face(ctx, model, settings, record);
    } else {
        bool backface = (attributes & 1) && (int32_t)gte_read_data(g, 24) < 0;
        if (!textured || !backface) {
            if (corners == 3) gte_execute(g, SHIP_GTE_AVSZ3);
            else gte_execute(g, SHIP_GTE_AVSZ4);
            if (!backface) {
                emit_model_packet(ctx, settings, record, kind, attributes, xy0, xy1, xy2, d,
                                  packed, indices);
            }
        }
    }
    if (before && before != ctx->packets)
        observe_model_face(settings, record, workspace, near, before);
}

#ifdef SHIP_PSX
/* Pack the projector and the four common textured runs together. A
 * separate untextured path leaves room in the 4 KiB instruction cache. */
static __attribute__((noinline)) void scenery_untextured(ShipRenderer *ctx, const ShipModel *model,
    const ShipModelSettings *settings, const ShipModelVertex *workspace, const uint8_t *record)
{
    /* Do not spill the textured loop's cached pointers across this call. */
    const SceneryTables tables = {model, psx_materials, psx_colors, ctx->ot + settings->depth_bias};
    render_model_face(ctx, model, settings, workspace, record, record[0], record[1], 1700, &tables);
}

/* Specialize once per model. Branching per face costs almost as much
 * as the depth tests and can leave GCC speculating every comparison. */
static inline __attribute__((always_inline)) void scenery_faces(ShipRenderer *ctx, const ShipModel *model,
    const ShipModelSettings *settings, ShipModelVertex *workspace, unsigned limit)
{
    const uint8_t *record = model->primitives;
    /* Keep the bank pointers and biased OT invariant across packet writes. */
    const SceneryTables tables = {model, psx_materials, psx_colors, ctx->ot + settings->depth_bias};
    int32_t remaining = model->primitive_count;
    do {
        record = RENDERER_ALIGNED(record);
        /* Fetch kind, flags and material together for each textured run. */
        uint32_t header = *(const uint32_t *)record;
        unsigned kind = (uint8_t)header;
#define SCENERY_RUN(k) \
        case k: \
            do { \
                const unsigned attributes = header >> 8; \
                render_model_face(ctx, model, settings, workspace, record, k, attributes, limit, &tables); \
                record += psx_face_bytes(k, attributes); \
                if (--remaining <= 0) return; \
                header = *(const uint32_t *)record; \
            } while ((uint8_t)header == k); \
            break
        switch (kind) {
        SCENERY_RUN(2); SCENERY_RUN(4); SCENERY_RUN(6); SCENERY_RUN(8);
        default:
            scenery_untextured(ctx, model, settings, workspace, record);
            record += psx_face_bytes(kind, record[1]);
            if (--remaining <= 0) return;
        }
#undef SCENERY_RUN
    } while (true);
}

__attribute__((noinline)) void psx_render_scenery(ShipRenderer *ctx, const ShipModel *model,
    const ShipModelSettings *settings, ShipModelVertex *workspace)
{
    const unsigned count = (model->vertex_count + 1) & ~1u;
    ctx->clip->mode = 0;
    ctx->clip->depth_bias = settings->depth_bias;
    memcpy(ctx->clip->offset, settings->translation, sizeof ctx->clip->offset);
    if (project_pairs(ctx, workspace, model->vertices, count, settings, true)) return;
    if (settings->above_near) scenery_faces(ctx, model, settings, workspace, 0);
    else scenery_faces(ctx, model, settings, workspace, 1700);
}
#endif

int32_t ship_renderer_model(ShipRenderer *ctx, const ShipModel *model,
                            ShipModelVertex *workspace, const ShipModelSettings *settings)
{
#ifdef SHIP_DS3D
#ifdef SHIP_DS_PACKED
    /* Packed scenery has no retail primitive list for the software path. */
    if (settings->track_space) return model_hw(ctx, model, settings);
#endif
#ifndef DS3D_NO_HW_MODELS
    if (!settings->verify_projection && !settings->observe) return model_hw(ctx, model, settings);
#endif
#endif
    Gte *g = ctx->gte;
    ShipClipInput *clip = ctx->clip;
    if (model->matrix) {
        gte_write_ctrl(g, 5, model->matrix->translation[0]);
        gte_write_ctrl(g, 6, model->matrix->translation[1]);
        gte_write_ctrl(g, 7, model->matrix->translation[2]);
        gte_write_ctrl(g, 0, model->matrix->rotation[0]);
        gte_write_ctrl(g, 1, model->matrix->rotation[1]);
        gte_write_ctrl(g, 2, model->matrix->rotation[2]);
        gte_write_ctrl(g, 3, model->matrix->rotation[3]);
        gte_write_ctrl(g, 4, model->matrix->rotation[4]);
    }
    clip->depth_bias = settings->depth_bias;
    clip->mode = settings->track_space ? 0 : 1;
    if (settings->track_space) memcpy(clip->offset, settings->translation, sizeof clip->offset);
    unsigned common = 15;
    unsigned count = (model->vertex_count + 1) & ~1u;
    if (ctx->scratch_only) {
        /* A kind-3 particle can read scratch[3 + slot], including words
         * from earlier views. Large models project into a private array. */
        if (workspace != (ShipModelVertex *)ctx->shared) return 0;
        const unsigned live = ((3 + SCENE_PARTICLE_COUNT) * sizeof(uint32_t) +
                               sizeof *workspace - 1) / sizeof *workspace;
        if (count > live) count = live;
    }
    /* Packed pairs are x0,y0,z0,z1,x1,y1. Only the partial scratch pass
     * can stop halfway through the last pair. */
    const int16_t (*pair)[6] = model->vertices;
    unsigned i = 0;
    if (!settings->reject_depth_wrap) {
#ifdef SHIP_PSX
        common = project_pairs(ctx, workspace, pair, count, settings, false);
#else
        common = settings->track_space ? project_pairs(ctx, workspace, pair, count, settings, true)
                                       : project_pairs(ctx, workspace, pair, count, settings, false);
#endif
        i = count & ~1u;
    }
    /* Depth rejection must stop before issuing the next RTPS, even in
     * the middle of a pair. Leave the rejected vertex's depth untouched. */
    for (; i < count; ++i) {
        const int16_t *p = pair[i / 2];
        const unsigned offset = (i & 1) * 4;
        const bool track = settings->track_space;
        int32_t x = p[offset], y = p[offset + 1], z = p[2 + (i & 1)];
        if (track) {
            x = (int32_t)((uint32_t)x + settings->translation[0]) >> 1;
            y = (int32_t)((uint32_t)y + settings->translation[1]) >> 1;
            z = (int32_t)((uint32_t)z + settings->translation[2]) >> 1;
        }
        ship_gte_vector(g, 0, x, y, z);
        gte_execute(g, SHIP_GTE_RTPS);
        uint32_t depth;
        workspace[i].sxy = projection_result(g, &depth);
        depth <<= track;
        if (depth > UINT16_MAX && settings->reject_depth_wrap && i < model->vertex_count)
            return model->primitives[0];
        workspace[i].depth = depth;
        workspace[i].outside = ship_vertex_outside(ctx->width, ctx->height, workspace[i].sx, workspace[i].sy);
        common &= workspace[i].outside;
    }
    /* Neither NCLIP/AVSZ nor the clipper writes the shared vertex scratch.
     * Their data FIFOs are reloaded by the next primitive. */
    if (ctx->scratch_only) return 0;
    const uint8_t *record = model->primitives;
    if (common) return record[0];
    const unsigned near_limit = settings->track_space ? 1700 : 250;
    int32_t remaining = model->primitive_count;
    do {
        record = RENDERER_ALIGNED(record);
        unsigned kind = record[0];
        /* Faces commonly arrive in same-format runs. Keep the stride
         * constant and dispatch again only when the format changes. */
#define FACE_RUN(k) \
        case k: \
            do { \
                render_model_face(ctx, model, settings, workspace, record, k, record[1], near_limit, NULL); \
                record += ship_model_stride[k]; \
                if (--remaining <= 0) return 0; \
            } while (record[0] == k); \
            break
        switch (kind) {
        FACE_RUN(1); FACE_RUN(2); FACE_RUN(3); FACE_RUN(4);
        FACE_RUN(5); FACE_RUN(6); FACE_RUN(7); FACE_RUN(8);
        default: return kind ? (int32_t)kind : -1;
        }
#undef FACE_RUN
    } while (true);
}

void ship_renderer_billboard_view(ShipRenderer *ctx, const int16_t rotation[9],
                                  int32_t aspect, int32_t screen, int32_t distance,
                                  MATRIX *matrix)
{
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned col = 0; col < 3; ++col)
            matrix->m[row][col] = row == 1 ?
                (int32_t)((uint32_t)((int32_t)rotation[row * 3 + col] * (int64_t)aspect)) >> 8 : rotation[row * 3 + col];
    matrix->t[0] = matrix->t[1] = 0;
    matrix->t[2] = distance >> 1;
    gte_write_ctrl(ctx->gte, 26, screen);
    ship_gte_matrix(ctx->gte, 0, matrix);
    for (unsigned i = 0; i < 3; ++i) {
        gte_write_ctrl(ctx->gte, 5 + i, matrix->t[i]);
        gte_write_ctrl(ctx->gte, 13 + i, gte_read_ctrl(ctx->gte, 5 + i));
    }
}

int32_t ship_renderer_billboards(ShipRenderer *ctx, const void *records,
                                 size_t stride, unsigned count, int32_t angle,
                                 int32_t aspect, ShipBillboardProjection output[49])
{
    Gte *g = ctx->gte;
    const uint8_t *record = records;
    gte_write_data(g, 0, 0); gte_write_data(g, 1, 0);
    unsigned accepted = 0;
    for (unsigned index = 0; index < count; ++index, record += stride) {
        if (!(model_native_half(record + 16) & 0x8000)) {
            continue;
        }
        int32_t xyz[3];
        bool fits = true;
        for (unsigned axis = 0; axis < 3; ++axis) {
            xyz[axis] = (int32_t)(model_native_word(record + axis * 4) + (uint32_t)ctx->translation[axis]);
            /* The signed-16 range is checked after the implicit /2:
             * the assembly accepts upper halves 0 and -1 here. */
            fits &= xyz[axis] >= -65536 && xyz[axis] <= 65535;
        }
        if (!fits) {
            continue;
        }
        gte_write_data(g, 9, xyz[0] >> 1);
        gte_write_data(g, 10, xyz[1] >> 1);
        gte_write_data(g, 11, xyz[2] >> 1);
        gte_execute(g, 0x4a49a012u);
        int32_t x = (int32_t)gte_read_data(g, 9), y = (int32_t)gte_read_data(g, 10), z = (int32_t)gte_read_data(g, 11);
        if (z < 125) {
            continue;
        }
        const int32_t rotation = (int32_t)((uint32_t)(int32_t)(int16_t)model_native_half(record + 18) + (uint32_t)angle);
        int32_t offsets[4][2];
        ship_billboard_shape(model_native_half(record + 12), model_native_half(record + 14), rotation, aspect, offsets);
        unsigned common = 15;
        for (unsigned i = 0; i < 4; ++i) {
            gte_write_ctrl(g, 5, (uint32_t)x + (uint32_t)offsets[i][0]);
            gte_write_ctrl(g, 6, (uint32_t)y + (uint32_t)offsets[i][1]);
            gte_write_ctrl(g, 7, z);
            gte_execute(g, 0x4a180001u);
            uint32_t xy = gte_read_data(g, 14);
            output[accepted].sxy[i] = xy;
            common &= ship_vertex_outside(ctx->width, ctx->height, (int16_t)xy, (int16_t)(xy >> 16));
        }
        output[accepted].index = index;
        output[accepted].depth = gte_read_data(g, 19) >> 5;
        if (common) continue;
        if (++accepted > 48) return -1;
    }
    return accepted;
}
