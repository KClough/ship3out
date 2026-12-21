#include "renderer_ops.h"
#include "asset.h"

#include <string.h>

/* Fixed-width geometry stays separate from native packet/asset pointers.
 * Arithmetic right shifts deliberately retain the original floor rounding. */
static void finish_track(Gte *g, int width, int height,
                         ShipTrackVertex *v, const ShipTrackVertex *next)
{
    v->depth = read_track(g, v, next);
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

static inline __attribute__((always_inline)) void track_triangle(
    POLY_FT3 *p, unsigned i, const uint8_t *color, uint32_t texture,
    uint32_t a, uint16_t ua, uint32_t b, uint16_t ub, uint32_t c, uint16_t uc)
{
#ifdef SHIP_PSX
    /* Three insertions into the same bucket draw in reverse. Store
     * that GPU order directly under one 21-word DMA tag. */
    ShipPacketWord *w = (ShipPacketWord *)p + 1 + (2 - i) * 7;
#else
    p += i;
    ShipPacketWord *w = (ShipPacketWord *)((uint8_t *)p + offsetof(POLY_FT3, r0));
#endif
    track_color(w, color, 0x24);
    w[1].word = a;
    w[2].uv = ua; w[2].texture = texture >> 16;
    w[3].word = b;
    w[4].uv = ub; w[4].texture = texture;
    w[5].word = c;
    w[6].uv = uc;
}

static __attribute__((noinline)) void emit_track_special(
    ShipRenderer *ctx, const ShipTrackFace *face, const ShipTrackVertex *const corner[4],
    const uint8_t *material, unsigned fragment, ShipTrackVertex *temporary,
    bool near, ShipOrderingTag *bucket)
{
    uint16_t uv[6];
#ifdef SHIP_PSX
    const uint16_t *tile = RENDERER_ALIGNED(material);
    uv[0] = tile[3]; uv[1] = tile[1];
    uv[2] = tile[0]; uv[3] = tile[2]; uv[4] = tile[4]; uv[5] = tile[5];
#else
    for (unsigned i = 0; i < 6; ++i) uv[i] = ship_asset_u16(material + i * 2);
#endif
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
    const unsigned u0 = uv[a + 2], u1 = uv[b + 2];
    unsigned u = ((u0 & 255u) + (u1 & 255u)) >> 1;
    unsigned v = ((u0 >> 8) + (u1 >> 8)) >> 1;
    temporary->sxy = gte_read_data(ctx->gte, 14);
    const uint16_t um = u | (v << 8);
    const uint8_t *color = face->color;
    const uint32_t texture = uv[0] | ((uint32_t)uv[1] << 16);
    const uint32_t p0 = corner[0]->sxy, p1 = corner[1]->sxy;
    const uint32_t p2 = corner[2]->sxy, p3 = corner[3]->sxy, m = temporary->sxy;
    POLY_FT3 *p = ctx->split;
    ctx->split += 3;
    if (fragment == 1) {
        track_triangle(p, 0, color, texture, p2, uv[4], p0, uv[2], m, um);
        track_triangle(p, 1, color, texture, m, um, p0, uv[2], p1, uv[3]);
        track_triangle(p, 2, color, texture, m, um, p1, uv[3], p3, uv[5]);
    } else {
        track_triangle(p, 0, color, texture, p0, uv[2], m, um, p2, uv[4]);
        track_triangle(p, 1, color, texture, m, um, p1, uv[3], p3, uv[5]);
        track_triangle(p, 2, color, texture, p2, uv[4], m, um, p3, uv[5]);
    }
    if (bucket) {
#ifdef SHIP_PSX
        link_packet(bucket, p, 21, false);
#else
        link_packet(bucket, p, 7, true);
        link_packet(bucket, p + 1, 7, true);
        link_packet(bucket, p + 2, 7, true);
#endif
    }
}

static inline __attribute__((always_inline)) void emit_track(
    ShipRenderer *ctx, const ShipTrackFace *face, const ShipTrackVertex *const corner[4],
    const uint8_t *material, unsigned fragment, ShipTrackVertex *temporary)
{
    const ShipTrackVertex *a = corner[0], *b = corner[1], *c = corner[2], *d = corner[3];
    const uint32_t az = a->depth_flags, bz = b->depth_flags, cz = c->depth_flags, dz = d->depth_flags;
    if ((az & bz & cz & dz) >> 16) return;
    const unsigned za = (uint16_t)az, zb = (uint16_t)bz, zc = (uint16_t)cz, zd = (uint16_t)dz;
    const unsigned depth = za + zb + zc + zd;
    const bool near = ((za - 125) | (zb - 125) | (zc - 125) | (zd - 125)) >> 31;
    ShipOrderingTag *bucket = track_bucket(ctx, 15 + (depth >> 7));
    if (near || fragment) {
        emit_track_special(ctx, face, corner, material, fragment, temporary, near, bucket);
        return;
    }

    material = RENDERER_ALIGNED(material);
#ifdef SHIP_PSX
    const ShipPacketWord *tile = (const ShipPacketWord *)material;
    const uint32_t uv23 = tile[2].word;
#else
    const uint32_t texture = ship_asset_u32(material);
    const uint32_t uv01 = ship_asset_u32(material + 4);
    const uint32_t uv23 = ship_asset_u32(material + 8);
#endif
    POLY_FT4 *p = ctx->quads++;
    ShipPacketWord *payload = (ShipPacketWord *)((uint8_t *)p + offsetof(POLY_FT4, r0));
    track_color(payload, face->color, 0x2c);
    payload[1].word = a->sxy;
#ifdef SHIP_PSX
    payload[2].word = tile[0].word;
    payload[3].word = b->sxy;
    payload[4].word = tile[1].word;
#else
    payload[2].uv = uv01;
    payload[2].texture = texture >> 16;
    payload[3].word = b->sxy;
    payload[4].uv = uv01 >> 16;
    payload[4].texture = texture;
#endif
    payload[5].word = c->sxy;
    payload[6].uv = uv23;
    payload[7].word = d->sxy;
    payload[8].uv = uv23 >> 16;
    if (bucket) link_packet(bucket, p, 9, true);
}

static inline void translate_track(ShipTrackVertex *v, const ShipTrackPoint *p,
                                   uint32_t tx, uint32_t ty, uint32_t tz)
{
#ifdef SHIP_PSX
    psx_translate_point(p, tx, ty, tz, &v->x, &v->y, &v->z);
#else
    const uint32_t x = p->x, y = p->y, z = p->z;
    v->x = (int32_t)(x + tx) >> 1;
    v->y = (int32_t)(y + ty) >> 1;
    v->z = (int32_t)(z + tz) >> 1;
#endif
}

/* Emit the four leaves in raster order. Level two uses a four-tile
 * row pitch in the texture bank; level one uses two. */
static __attribute__((noinline)) void emit_children(
    ShipRenderer *ctx, const ShipTrackFace *face, const ShipTrackVertex *const v[4],
    ShipTrackVertex *m, const uint8_t *tile, unsigned pitch, unsigned top, unsigned bottom)
{
    const ShipTrackVertex *children[4][4] = {
        {v[0], m, m + 1, m + 4}, {m, v[1], m + 4, m + 2},
        {m + 1, m + 4, v[2], m + 3}, {m + 4, m + 2, m + 3, v[3]}
    };
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned offset = (i & 1) * 12 + (i >= 2 ? pitch : 0);
        emit_track(ctx, face, children[i], tile + offset, i >= 2 ? bottom : top, m + 5);
    }
}

/* Isolate the two-level traversal so the common strip loop need not
 * preserve nine vertex pointers across calls or unroll four quadrants. */
static __attribute__((noinline)) void emit_quadrants(
    ShipRenderer *ctx, const ShipTrackFace *f, const ShipTrackVertex *const corner[4],
    ShipTrackVertex *mid, const uint8_t *material)
{
    static const uint8_t child[4][4] = {{0, 4, 5, 8}, {4, 1, 8, 6},
                                       {5, 8, 2, 7}, {8, 6, 7, 3}};
    const ShipTrackVertex *parent[9] = {corner[0], corner[1], corner[2], corner[3],
                                       &mid[0], &mid[1], &mid[2], &mid[3], &mid[4]};
    for (unsigned quadrant = 0; quadrant < 4; ++quadrant) {
        const ShipTrackVertex *q[4];
        for (unsigned i = 0; i < 4; ++i) q[i] = parent[child[quadrant][i]];
        if (q[0]->outside & q[1]->outside & q[2]->outside & q[3]->outside)
            continue;
        subdivide_track(ctx, mid + 5, q);
        const unsigned tile = (quadrant / 2) * 8 + (quadrant % 2) * 2;
        emit_children(ctx, f, q, mid + 5, material + 60 + tile * 12, 48, 0, 0);
    }
}

#ifdef SHIP_PSX
/* A strip appends its subdivision vertices after the base pairs. Until
 * the next strip in this view, each left vertex is still available for
 * the matching right edge. Never copy the particle-visible pad halfword. */
static inline void reuse_left(ShipTrackVertex *v)
{
    memcpy(v + 1, v, offsetof(ShipTrackVertex, pad));
    v[1].sxy = v->sxy;
    v[1].depth_flags = v->depth_flags;
}

static bool shares_edge(const ShipTrackFace *strip, const ShipTrackFace *previous, unsigned count)
{
    if (!previous || strip->point[2] != previous->point[3]) return false;
    for (unsigned i = 0; i < count; ++i)
        if (strip[i].point[1] != previous[i].point[0]) return false;
    return true;
}
#endif

bool ship_renderer_track(ShipRenderer *ctx, const ShipTrackPoint *points,
                         const ShipTrackFace *faces, unsigned first,
                         unsigned face_count, unsigned selector,
#ifdef SHIP_PSX
                         const ShipTrackFace *previous,
#endif
                         const uint8_t *texture_table)
{
    ShipTrackVertex *work = ctx->track_workspace;
    const ShipTrackFace *strip = &faces[first];
    unsigned common = 15;
    ctx->clip->mode = 2;
    ctx->clip->depth_bias = 15;
    /* 80170254 starts with the trailing pair, then each leading pair. */
    const uint32_t tx = ctx->translation[0], ty = ctx->translation[1], tz = ctx->translation[2];
    Gte *g = ctx->gte;
    const int width = ctx->width, height = ctx->height;
#ifdef SHIP_PSX
    /* Hardware consumers here read only the newest SXY/SZ; subsequent
     * face and triangle operations load their own complete FIFOs. */
    if (shares_edge(strip, previous, face_count)) {
        reuse_left(work);
        translate_track(work, &points[strip->point[3]], tx, ty, tz);
        start_track(g, work);
        common &= work[1].outside;
        ShipTrackVertex *v = work;
        for (unsigned i = 0; i < face_count; ++i, v += 2) {
            reuse_left(v + 2);
            translate_track(v + 2, &points[strip[i].point[0]], tx, ty, tz);
            finish_track(g, width, height, v, v + 2);
            common &= v->outside & v[3].outside;
        }
        finish_track(g, width, height, v, NULL);
        common &= v->outside;
    } else
#endif
    {
        translate_track(work, &points[strip->point[3]], tx, ty, tz);
        start_track(g, work);
        translate_track(work + 1, &points[strip->point[2]], tx, ty, tz);
        finish_track(g, width, height, work, work + 1);
        common &= work->outside;
        ShipTrackVertex *last = work + 1;
        for (unsigned i = 0; i < face_count; ++i, last += 2) {
            int left, right;
            track_indices(&strip[i], &left, &right);
            translate_track(last + 1, &points[left], tx, ty, tz);
            finish_track(g, width, height, last, last + 1);
            common &= last->outside;
            translate_track(last + 2, &points[right], tx, ty, tz);
            finish_track(g, width, height, last + 1, last + 2);
            common &= last[1].outside;
        }
        finish_track(g, width, height, last, NULL);
        common &= last->outside;
    }
    if (common) return false;
    if (ctx->scratch_only && face_count >= 3) return true;
    ShipTrackVertex *mid = &work[2 + face_count * 2];
    const unsigned top = selector == 6 ? 1 : (selector == 5 || selector == 7 ? 2 : 0);
    const unsigned bottom = selector == 4;
    const bool subdivided = selector >= 2 && selector <= 5;
    for (unsigned face = 0; face < face_count; ++face) {
        const ShipTrackFace *f = &strip[face];
        const ShipTrackVertex *corner[4] = {&work[face * 2], &work[face * 2 + 2],
                                           &work[face * 2 + 1], &work[face * 2 + 3]};
        const uint8_t *material = texture_table + f->texture * 504 + ((f->flags & 4) ? 252 : 0);
        if (!subdivided) {
            emit_track(ctx, f, corner, material, top, mid);
            continue;
        }
        if (corner[0]->outside & corner[1]->outside & corner[2]->outside & corner[3]->outside)
            continue;
        subdivide_track(ctx, mid, corner);
        if (selector == 3)
            emit_quadrants(ctx, f, corner, mid, material);
        else
            emit_children(ctx, f, corner, mid, material + 12, 24, top, bottom);
    }
    return true;
}

static inline __attribute__((always_inline)) void emit_triangle(
    ShipRenderer *ctx, const ShipTriangleVertex *const v[3],
    ShipPacketWord *p, unsigned flags, uint32_t texture, unsigned material)
{
    const bool gouraud = material & 2, textured = material & 1;
    const unsigned stride = 1 + gouraud + textured;
    const unsigned code = 0x20 | (gouraud << 4) | (textured << 2) | ((flags & 4) >> 1);
    const ShipTriangleVertex *first = gouraud ? v[0] : ctx->triangle_workspace->vertex;
    uint32_t color;
    memcpy(&color, RENDERER_ALIGNED(&first->color), 4);
    p[0].word = (color & 0xffffffu) | (code << 24);
    p[1].word = v[0]->sxy;
    p[1 + stride].word = v[1]->sxy;
    p[1 + 2 * stride].word = v[2]->sxy;
    if (gouraud) {
        memcpy(&p[stride], RENDERER_ALIGNED(&v[1]->color), 4);
        memcpy(&p[2 * stride], RENDERER_ALIGNED(&v[2]->color), 4);
    }
    if (textured) {
        p[2].word = v[0]->uv | (texture & 0xffff0000u);
        p[2 + stride].word = v[1]->uv | (texture << 16);
        p[2 + 2 * stride].uv = v[2]->uv;
    }
}

/* Floor each byte independently. Mask the low bits before shifting so
 * odd components cannot carry into their neighbours. */
static inline uint32_t triangle_average(uint32_t a, uint32_t b)
{
    return (a & b) + (((a ^ b) & 0xfefefefeu) >> 1);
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
    ship_renderer_triangle_project(ctx, triangle->flags, triangle->texture, selector);
}

void ship_renderer_triangle_project(ShipRenderer *ctx, unsigned flags, uint32_t texture, unsigned selector)
{
    ShipTriangleWorkspace *work = ctx->triangle_workspace;
    ShipTriangleVertex *v = work->vertex;
    Gte *g = ctx->gte;
    unsigned material = flags >> 6;
    load_triangle_vectors(g, v);
    gte_execute(g, 0x4a280030u);
    int x = (v[0].x + v[1].x) >> 1;
    int y = (v[0].y + v[1].y) >> 1;
    int z = (v[0].z + v[1].z) >> 1;
    v[3].x = x; v[3].y = y; v[3].z = z;
    /* Cover AVSZ3 with the remaining midpoint work. */
    gte_execute(g, 0x4b58002du);
    v[4].x = (v[0].x + x) >> 1; v[4].y = (v[0].y + y) >> 1; v[4].z = (v[0].z + z) >> 1;
    v[5].x = (v[1].x + x) >> 1; v[5].y = (v[1].y + y) >> 1; v[5].z = (v[1].z + z) >> 1;
    unsigned depth = gte_read_data(g, 7) >> 5;
    store_triangle_screen(g, v);
    gte_execute(g, 0x4b400006u);
    if (!depth) return;
    bool direct = depth >= 26;
    if (direct && (flags & 1) && (int32_t)gte_read_data(g, 24) < 0) return;
    unsigned level = work->subdivision[(selector << 2) | ((flags >> 4) & 3)];
    /* Even the non-subdivided path loads V0 with the midpoint. */
    if (!level) {
        ship_gte_vector(g, 0, x, y, z);
    } else {
        load_triangle_vectors(g, v + 3);
        gte_execute(g, 0x4a280030u);
        /* The assembly interpolates stale colour/UV fields too, including
         * untextured/flat materials. Keep those workspace writes exact. */
        uint32_t a, b;
        memcpy(&a, RENDERER_ALIGNED(&v[0].color), 4);
        memcpy(&b, RENDERER_ALIGNED(&v[1].color), 4);
        uint32_t mid = triangle_average(a, b);
        uint32_t left = triangle_average(a, mid), right = triangle_average(b, mid);
        memcpy(&v[3].color, &mid, 3);
        memcpy(&v[4].color, &left, 3);
        memcpy(&v[5].color, &right, 3);
        v[3].uv = triangle_average(v[0].uv, v[1].uv);
        v[4].uv = triangle_average(v[0].uv, v[3].uv);
        v[5].uv = triangle_average(v[1].uv, v[3].uv);
        store_triangle_screen(g, v + 3);
    }
    if (ctx->scratch_only) return;
    const uint8_t *indices = work->indices + level * 12;
    ShipOrderingTag *bucket = track_bucket(ctx, depth + 20);
#ifdef SHIP_PSX
    if (direct && material == 3 && bucket) {
        /* All children share a depth. Reverse the payloads, not the
         * commands within them, to match repeated head insertion. */
        const unsigned count = 1u << level;
        ShipPacketWord *packet = (ShipPacketWord *)ctx->packets;
        link_packet(bucket, packet, 9 * count, false);
        for (unsigned i = count; i; --i, indices += 3) {
            const ShipTriangleVertex *vertices[] = {&v[indices[0]], &v[indices[1]], &v[indices[2]]};
            emit_triangle(ctx, vertices, packet + 1 + 9 * (i - 1), flags, texture, 3);
        }
        ctx->packets = (uint8_t *)(packet + 1 + 9 * count);
        return;
    }
#endif
    for (unsigned i = 0; i < (1u << level); ++i, indices += 3) {
        const ShipTriangleVertex *vertices[3] = {&v[indices[0]], &v[indices[1]], &v[indices[2]]};
        if (direct) {
            static const uint8_t lengths[] = {4, 7, 6, 9};
            static const uint8_t sizes[] = {sizeof(POLY_F3), sizeof(POLY_FT3), sizeof(POLY_G3), sizeof(POLY_GT3)};
            uint8_t *packet = ctx->packets;
            emit_triangle(ctx, vertices, (ShipPacketWord *)(packet + offsetof(POLY_F3, r0)), flags, texture, material);
            if (bucket) link_packet(bucket, packet, lengths[material], false);
            else setlen((ShipOrderingTag *)packet, lengths[material]);
            ctx->packets += sizes[material];
        } else {
            ShipClipInput *c = ctx->clip;
            c->flags = flags;
            if (!(material & 1)) texture = UINT32_MAX;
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
