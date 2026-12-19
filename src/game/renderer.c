#include "renderer.h"
#include "asset.h"

#include <string.h>

/* Fixed-width geometry stays separate from native packet/asset pointers.
 * Arithmetic right shifts deliberately retain the original floor rounding. */
static void start_track(Gte *g, const ShipTrackVertex *v)
{
    ship_gte_vector(g, 0, v->x, v->y, v->z);
    gte_execute(g, SHIP_GTE_RTPS);
}

static void finish_track(Gte *g, int width, int height,
                         ShipTrackVertex *v, const ShipTrackVertex *next)
{
    uint32_t depth;
    const uint32_t next_xy = next ? (uint16_t)next->x | ((uint32_t)(uint16_t)next->y << 16) : 0;
    const uint32_t next_z = next ? (uint16_t)next->z : 0;
    uint32_t xy = projection_result(g, next_xy, next_z, &depth);
    if (next) {
        gte_write_data(g, 0, next_xy);
        gte_write_data(g, 1, next_z);
        gte_execute(g, SHIP_GTE_RTPS);
    }
    v->sx = (int16_t)xy; v->sy = (int16_t)(xy >> 16);
    v->depth = (uint16_t)depth;
    v->outside = ship_vertex_outside(width, height, v->sx, v->sy);
}

static inline void track_midpoint(ShipTrackVertex *out, const ShipTrackVertex *a,
                                  const ShipTrackVertex *b)
{
    out->x = (a->x + b->x) >> 1;
    out->y = (a->y + b->y) >> 1;
    out->z = (a->z + b->z) >> 1;
}

/* 801704f0: four edge midpoints and the centre. The centre is the average
 * of two already-rounded edge midpoints, not the average of all corners. */
static void subdivide_track(ShipRenderer *ctx, ShipTrackVertex *out,
                            const ShipTrackVertex *const corner[4])
{
    Gte *g = ctx->gte;
    const int width = ctx->width, height = ctx->height;
    track_midpoint(out, corner[0], corner[1]);
    start_track(g, out);
    track_midpoint(out + 1, corner[0], corner[2]);
    finish_track(g, width, height, out, out + 1);
    track_midpoint(out + 2, corner[1], corner[3]);
    finish_track(g, width, height, out + 1, out + 2);
    track_midpoint(out + 3, corner[2], corner[3]);
    finish_track(g, width, height, out + 2, out + 3);
    track_midpoint(out + 4, out + 1, out + 2);
    finish_track(g, width, height, out + 3, out + 4);
    finish_track(g, width, height, out + 4, NULL);
}

/* Distant strips and scenery can project beyond the frame's 1074 tags.
 * Keep the packet sequence for projection witnesses, but don't link them. */
static ShipOrderingTag *track_bucket(ShipRenderer *ctx, unsigned index)
{
    return index < 1074 ? &ctx->ot[index] : NULL;
}

static __attribute__((noinline)) void emit_track_special(
    ShipRenderer *ctx, const ShipTrackFace *face, const ShipTrackVertex *const corner[4],
    const uint8_t *material, unsigned fragment, ShipTrackVertex *temporary,
    bool near, ShipOrderingTag *bucket)
{
    uint16_t uv[6];
    for (unsigned i = 0; i < 6; ++i) uv[i] = ship_asset_u16(material + i * 2);
    if (near) {
        /* 80170b5c: the C clipper consumes model coordinates, not the
         * projected corners. It also retains its own depth calculation. */
        ShipClipInput *c = ctx->clip;
        c->flags = 1;
        c->tpage = uv[0]; c->clut = uv[1];
        c->attributes = 5;
        memcpy(&c->colors[0], face->color, sizeof c->colors[0]);
        for (unsigned i = 0; i < 4; ++i) {
            c->uv[i].packed = uv[i + 2];
            c->x[i] = corner[i]->x; c->y[i] = corner[i]->y; c->z[i] = corner[i]->z;
        }
        c->count = 4;
        ship_renderer_clip(ctx);
        return;
    }
    /* 8016fd34 splits edge 2--3; 8016fefc splits edge 0--1.
     * Only XYZ and SXY are written to this temporary, unlike 801704f0. */
    unsigned a = fragment == 1 ? 2 : 0, b = a + 1;
    track_midpoint(temporary, corner[a], corner[b]);
    start_track(ctx->gte, temporary);
    uint32_t xy = gte_read_data(ctx->gte, 14);
    temporary->sx = (int16_t)xy; temporary->sy = (int16_t)(xy >> 16);
    unsigned u = ((uv[a + 2] & 255u) + (uv[b + 2] & 255u)) >> 1;
    unsigned v = ((uv[a + 2] >> 8) + (uv[b + 2] >> 8)) >> 1;
    const ShipTrackVertex *vertices[5] = {corner[0], corner[1], corner[2], corner[3], temporary};
    uint16_t texcoords[5] = {uv[2], uv[3], uv[4], uv[5], (uint16_t)(u | (v << 8))};
    static const uint8_t order[2][3][3] = {
        {{2, 0, 4}, {4, 0, 1}, {4, 1, 3}},
        {{0, 4, 2}, {4, 1, 3}, {2, 4, 3}}
    };
    for (unsigned i = 0; i < 3; ++i) {
        POLY_FT3 *p = ctx->split++;
        unsigned i0 = order[fragment - 1][i][0];
        unsigned i1 = order[fragment - 1][i][1];
        unsigned i2 = order[fragment - 1][i][2];
        memcpy(&p->r0, face->color, 3);
        p->x0 = vertices[i0]->sx; p->y0 = vertices[i0]->sy;
        p->x1 = vertices[i1]->sx; p->y1 = vertices[i1]->sy;
        p->x2 = vertices[i2]->sx; p->y2 = vertices[i2]->sy;
        p->tpage = uv[0]; p->clut = uv[1];
        memcpy(&p->u0, &texcoords[i0], 2);
        memcpy(&p->u1, &texcoords[i1], 2);
        memcpy(&p->u2, &texcoords[i2], 2);
        if (bucket) ship_renderer_link(bucket, p);
    }
}

static void emit_track(ShipRenderer *ctx, const ShipTrackFace *face,
                       const ShipTrackVertex *const corner[4],
                       const uint8_t *material, unsigned fragment,
                       ShipTrackVertex *temporary)
{
    const ShipTrackVertex *a = corner[0], *b = corner[1], *c = corner[2], *d = corner[3];
    if (a->outside & b->outside & c->outside & d->outside) return;
    const unsigned depth = a->depth + b->depth + c->depth + d->depth;
    const bool near = (a->depth < 125) | (b->depth < 125) | (c->depth < 125) | (d->depth < 125);
    ShipOrderingTag *bucket = track_bucket(ctx, 15 + (depth >> 7));
    if (near || fragment) {
        emit_track_special(ctx, face, corner, material, fragment, temporary, near, bucket);
        return;
    }

#ifdef SHIP_PSX
    /* Native ShipTextureBank entries and all 12-byte tiles are word-aligned. */
    material = __builtin_assume_aligned(material, 4);
#endif
    const uint32_t texture = ship_asset_u32(material);
    const uint32_t uv01 = ship_asset_u32(material + 4);
    const uint32_t uv23 = ship_asset_u32(material + 8);
    POLY_FT4 *p = ctx->quads++;
    ShipPacketWord *payload = (ShipPacketWord *)((uint8_t *)p + offsetof(POLY_FT4, r0));
    memcpy(&p->r0, face->color, 3);
    payload[1].word = a->sxy;
    payload[2].uv = uv01;
    payload[2].texture = texture >> 16;
    payload[3].word = b->sxy;
    payload[4].uv = uv01 >> 16;
    payload[4].texture = texture;
    payload[5].word = c->sxy;
    payload[6].uv = uv23;
    payload[7].word = d->sxy;
    payload[8].uv = uv23 >> 16;
    if (bucket) ship_renderer_link(bucket, p);
}

static inline void translate_track(ShipTrackVertex *v, const ShipTrackPoint *p,
                                   uint32_t tx, uint32_t ty, uint32_t tz)
{
    v->x = (int32_t)(p->x + tx) >> 1;
    v->y = (int32_t)(p->y + ty) >> 1;
    v->z = (int32_t)(p->z + tz) >> 1;
}

bool ship_renderer_track(ShipRenderer *ctx, const ShipTrackPoint *points,
                         const ShipTrackFace *faces, unsigned first,
                         unsigned face_count, unsigned selector,
                         const uint8_t *texture_table)
{
    ShipTrackVertex *work = ctx->track_workspace;
    const ShipTrackFace *strip = &faces[first];
    unsigned common = 15;
    ctx->clip->mode = 2;
    ctx->clip->depth_bias = 15;
    /* 80170254 projects the first face's trailing pair, then every face's
     * leading pair. Preserve this sequence: the GTE FIFOs are observable. */
    const uint32_t tx = ctx->translation[0], ty = ctx->translation[1], tz = ctx->translation[2];
    Gte *g = ctx->gte;
    const int width = ctx->width, height = ctx->height;
    translate_track(work, &points[strip->point[3]], tx, ty, tz);
    start_track(g, work);
    translate_track(work + 1, &points[strip->point[2]], tx, ty, tz);
    finish_track(g, width, height, work, work + 1);
    common &= work->outside;
    ShipTrackVertex *last = work + 1;
    for (unsigned i = 0; i < face_count; ++i, last += 2) {
        translate_track(last + 1, &points[strip[i].point[0]], tx, ty, tz);
        finish_track(g, width, height, last, last + 1);
        common &= last->outside;
        translate_track(last + 2, &points[strip[i].point[1]], tx, ty, tz);
        finish_track(g, width, height, last + 1, last + 2);
        common &= last[1].outside;
    }
    finish_track(g, width, height, last, NULL);
    common &= last->outside;
    if (common) return false;
    if (ctx->scratch_only && face_count >= 3) return true;
    ShipTrackVertex *mid = &work[2 + face_count * 2];
    unsigned fragments[4] = {0, 0, 0, 0};
    if (selector == 4) fragments[1] = 1;
    if (selector == 5) fragments[0] = 2;
    if (selector == 6) fragments[0] = 1;
    if (selector == 7) fragments[0] = 2;
    unsigned level = selector == 3 ? 2 : (selector == 2 || selector == 4 || selector == 5);
    static const uint8_t child[4][4] = {{0, 4, 5, 8}, {4, 1, 8, 6},
                                       {5, 8, 2, 7}, {8, 6, 7, 3}};
    for (unsigned face = 0; face < face_count; ++face) {
        const ShipTrackFace *f = &strip[face];
        const ShipTrackVertex *corner[4] = {&work[face * 2], &work[face * 2 + 2],
                                           &work[face * 2 + 1], &work[face * 2 + 3]};
        const uint8_t *material = texture_table + f->texture * 504 + ((f->flags & 4) ? 252 : 0);
        if (!level) {
            emit_track(ctx, f, corner, material, fragments[0], mid);
            continue;
        }
        if (corner[0]->outside & corner[1]->outside & corner[2]->outside & corner[3]->outside)
            continue;
        subdivide_track(ctx, mid, corner);
        const ShipTrackVertex *parent[9] = {corner[0], corner[1], corner[2], corner[3],
                                           &mid[0], &mid[1], &mid[2], &mid[3], &mid[4]};
        for (unsigned quadrant = 0; quadrant < 4; ++quadrant) {
            const ShipTrackVertex *q[4];
            for (unsigned i = 0; i < 4; ++i) q[i] = parent[child[quadrant][i]];
            if (level == 1) {
                emit_track(ctx, f, q, material + 12 + quadrant * 12,
                            fragments[quadrant / 2], mid + 5);
                continue;
            }
            if (q[0]->outside & q[1]->outside & q[2]->outside & q[3]->outside)
                continue;
            subdivide_track(ctx, mid + 5, q);
            const ShipTrackVertex *nested[9] = {q[0], q[1], q[2], q[3],
                &mid[5], &mid[6], &mid[7], &mid[8], &mid[9]};
            for (unsigned sub = 0; sub < 4; ++sub) {
                const ShipTrackVertex *s[4];
                for (unsigned i = 0; i < 4; ++i) s[i] = nested[child[sub][i]];
                unsigned tile = (quadrant / 2) * 8 + (quadrant % 2) * 2 + (sub / 2) * 4 + sub % 2;
                /* Only selector 3 reaches this level; it has no split edges. */
                emit_track(ctx, f, s, material + 60 + tile * 12, 0, mid + 10);
            }
        }
    }
    return true;
}

static void emit_triangle(ShipRenderer *ctx, const ShipTriangleVertex *const v[3],
                          ShipOrderingTag *bucket, unsigned flags, uint32_t texture)
{
    uint8_t *packet = ctx->packets;
    switch (flags >> 6) {
    case 0: {
        POLY_F3 *p = (POLY_F3 *)ctx->packets;
        memcpy(&p->r0, &ctx->triangle_workspace->vertex[0].color, 4);
        memcpy(&p->x0, &v[0]->sxy, 4); memcpy(&p->x1, &v[1]->sxy, 4); memcpy(&p->x2, &v[2]->sxy, 4);
        setPolyF3(p);
        if (flags & 4) { setSemiTrans(p, 1); }
        ctx->packets += sizeof *p;
        break;
    }
    case 1: {
        POLY_FT3 *p = (POLY_FT3 *)ctx->packets;
        p->tpage = (uint16_t)texture; p->clut = (uint16_t)(texture >> 16);
        memcpy(&p->u0, &v[0]->uv, 2); memcpy(&p->u1, &v[1]->uv, 2); memcpy(&p->u2, &v[2]->uv, 2);
        memcpy(&p->r0, &ctx->triangle_workspace->vertex[0].color, 4);
        memcpy(&p->x0, &v[0]->sxy, 4); memcpy(&p->x1, &v[1]->sxy, 4); memcpy(&p->x2, &v[2]->sxy, 4);
        setPolyFT3(p);
        if (flags & 4) { setSemiTrans(p, 1); }
        ctx->packets += sizeof *p;
        break;
    }
    case 2: {
        POLY_G3 *p = (POLY_G3 *)ctx->packets;
        memcpy(&p->r0, &v[0]->color, 4); memcpy(&p->r1, &v[1]->color, 4); memcpy(&p->r2, &v[2]->color, 4);
        memcpy(&p->x0, &v[0]->sxy, 4); memcpy(&p->x1, &v[1]->sxy, 4); memcpy(&p->x2, &v[2]->sxy, 4);
        setPolyG3(p);
        if (flags & 4) { setSemiTrans(p, 1); }
        ctx->packets += sizeof *p;
        break;
    }
    case 3: {
        POLY_GT3 *p = (POLY_GT3 *)ctx->packets;
        p->tpage = (uint16_t)texture; p->clut = (uint16_t)(texture >> 16);
        memcpy(&p->u0, &v[0]->uv, 2); memcpy(&p->u1, &v[1]->uv, 2); memcpy(&p->u2, &v[2]->uv, 2);
        memcpy(&p->r0, &v[0]->color, 4); memcpy(&p->r1, &v[1]->color, 4); memcpy(&p->r2, &v[2]->color, 4);
        memcpy(&p->x0, &v[0]->sxy, 4); memcpy(&p->x1, &v[1]->sxy, 4); memcpy(&p->x2, &v[2]->sxy, 4);
        setPolyGT3(p);
        if (flags & 4) { setSemiTrans(p, 1); }
        ctx->packets += sizeof *p;
        break;
    }
    }
    if (bucket) ship_renderer_link(bucket, packet);
}

void ship_renderer_triangle_load(ShipRenderer *ctx, const ShipRenderTriangle *triangle)
{
    ShipTriangleVertex *v = ctx->triangle_workspace->vertex;
    const unsigned material = triangle->flags >> 6;
    for (unsigned i = 0; i < 3; ++i) {
        const ShipTrackPoint *p = triangle->point[i];
        v[i].x = (int16_t)((int32_t)((uint32_t)p->x + (uint32_t)ctx->translation[0]) >> 1);
        v[i].y = (int16_t)((int32_t)((uint32_t)p->y + (uint32_t)ctx->translation[1]) >> 1);
        v[i].z = (int16_t)((int32_t)((uint32_t)p->z + (uint32_t)ctx->translation[2]) >> 1);
        if (i == 0 || material >= 2) memcpy(&v[i].color, &triangle->color[i], 3);
        if (material & 1) v[i].uv = triangle->uv[i];
    }
}

void ship_renderer_triangle(ShipRenderer *ctx, const ShipRenderTriangle *triangle,
                            unsigned selector)
{
    ship_renderer_triangle_load(ctx, triangle);
    if (!triangle->visible) return;
    ShipTriangleWorkspace *work = ctx->triangle_workspace;
    ShipTriangleVertex *v = work->vertex;
    Gte *g = ctx->gte;
    unsigned material = triangle->flags >> 6;
    /* COP2 register indices must be literal to avoid per-transfer dispatch. */
    ship_gte_vector(g, 0, v[0].x, v[0].y, v[0].z);
    ship_gte_vector(g, 1, v[1].x, v[1].y, v[1].z);
    ship_gte_vector(g, 2, v[2].x, v[2].y, v[2].z);
    gte_execute(g, 0x4a280030u);
    int x = (v[0].x + v[1].x) >> 1;
    int y = (v[0].y + v[1].y) >> 1;
    int z = (v[0].z + v[1].z) >> 1;
    v[3].x = x; v[3].y = y; v[3].z = z;
    v[4].x = (v[0].x + x) >> 1; v[4].y = (v[0].y + y) >> 1; v[4].z = (v[0].z + z) >> 1;
    v[5].x = (v[1].x + x) >> 1; v[5].y = (v[1].y + y) >> 1; v[5].z = (v[1].z + z) >> 1;
    gte_execute(g, 0x4b58002du);
    unsigned depth = gte_read_data(g, 7) >> 5;
    v[0].sxy = gte_read_data(g, 12); v[1].sxy = gte_read_data(g, 13);
    gte_execute(g, 0x4b400006u);
    v[2].sxy = gte_read_data(g, 14);
    if (!depth) return;
    bool direct = depth >= 26;
    if (direct && (triangle->flags & 1) && (int32_t)gte_read_data(g, 24) < 0) return;
    unsigned level = work->subdivision[(selector << 2) | ((triangle->flags >> 4) & 3)];
    /* Even the non-subdivided path loads V0 with the midpoint. */
    gte_write_data(g, 0, (uint16_t)v[3].x | ((uint32_t)(uint16_t)v[3].y << 16));
    gte_write_data(g, 1, (uint16_t)v[3].z);
    if (level) {
        ship_gte_vector(g, 1, v[4].x, v[4].y, v[4].z);
        ship_gte_vector(g, 2, v[5].x, v[5].y, v[5].z);
        gte_execute(g, 0x4a280030u);
        /* The assembly interpolates stale colour/UV fields too, including
         * untextured/flat materials. Keep those workspace writes exact. */
        for (unsigned component = 0; component < 5; ++component) {
            uint8_t *a = (uint8_t *)&v[0].color;
            uint8_t *b = (uint8_t *)&v[1].color;
            unsigned offset = component < 3 ? component : component + 1;
            int midpoint = (a[offset] + b[offset]) >> 1;
            ((uint8_t *)&v[3].color)[offset] = (uint8_t)midpoint;
            ((uint8_t *)&v[4].color)[offset] = (uint8_t)((a[offset] + midpoint) >> 1);
            ((uint8_t *)&v[5].color)[offset] = (uint8_t)((b[offset] + midpoint) >> 1);
        }
        v[3].sxy = gte_read_data(g, 12);
        v[4].sxy = gte_read_data(g, 13);
        v[5].sxy = gte_read_data(g, 14);
    }
    if (ctx->scratch_only) return;
    const uint8_t *indices = work->indices + level * 12;
    ShipOrderingTag *bucket = track_bucket(ctx, depth + 20);
    for (unsigned i = 0; i < (1u << level); ++i, indices += 3) {
        const ShipTriangleVertex *vertices[3] = {&v[indices[0]], &v[indices[1]], &v[indices[2]]};
        if (direct) {
            emit_triangle(ctx, vertices, bucket, triangle->flags, triangle->texture);
        } else {
            ShipClipInput *c = ctx->clip;
            c->flags = triangle->flags;
            uint32_t texture = (material & 1) ? triangle->texture : UINT32_MAX;
            c->tpage = (uint16_t)texture; c->clut = (uint16_t)(texture >> 16);
            c->attributes = (uint8_t)(4 | material);
            if (material < 2) c->colors[0] = v[0].color;
            for (unsigned j = 0; j < 3; ++j) {
                if (material >= 2) c->colors[j] = vertices[j]->color;
                if (material & 1) c->uv[j].packed = vertices[j]->uv;
                c->x[j] = vertices[j]->x; c->y[j] = vertices[j]->y; c->z[j] = vertices[j]->z;
            }
            ship_renderer_clip(ctx);
        }
    }
}
