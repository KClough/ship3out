/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "renderer.h"
#include <string.h>

typedef struct {
    s16 sx, sy;
    CVECTOR color;
    s16 x, y, z;
    ShipClipUV uv;
} ClipVertex;

#define LINK_PRIM(ot, p, depth_offset) ship_renderer_link((ot), (p))
#define ADVANCE_PRIM(p, reg) (ctx->packets += sizeof(*(p)))

void ship_renderer_clip(ShipRenderer *ctx)
{
    ClipVertex buffer0[16], buffer1[16];
    ClipVertex *input = buffer0, *output = buffer1, *swap;
    s16 produced = 0;
    s32 depth = 0;
    s32 count = ctx->clip->count;
    s32 screen = ctx->screen;
    s32 horizontal = ctx->horizontal;
    s32 vertical = ctx->vertical;
    s32 near = ctx->near;
    u8 flags = ctx->clip->flags;
    const s16 (*vertices)[6] = ctx->clip->vertices;
    ShipClipOrder quad_order, tri_order;
    s16 *order;
    s32 i, prev;
    s32 tx, ty, tz;
    ClipVertex *dst;

    if (ctx->clip->mode != 1) {
        screen >>= 1;
        horizontal >>= 1;
        vertical >>= 1;
        near >>= 1;
    }
    if (!(ctx->clip->attributes & 4)) {
        for (prev = 0; prev < count; prev++) {
            i = ctx->clip->indices[prev];
            if (!(i & 1)) {
                ctx->clip->x[prev] = vertices[i >> 1][0];
                ctx->clip->y[prev] = vertices[i >> 1][1];
                ctx->clip->z[prev] = vertices[i >> 1][2];
            } else {
                ctx->clip->x[prev] = vertices[i >> 1][4];
                ctx->clip->y[prev] = vertices[i >> 1][5];
                ctx->clip->z[prev] = vertices[i >> 1][3];
            }
        }
    }
    quad_order = ctx->quad_order;
    tri_order = ctx->tri_order;
    order = quad_order.index;
    if (count == 3) order = tri_order.index;
    for (i = 0; i < count; i++) {
        s32 x, y, z;
        if (ctx->clip->mode == 0) {
            ctx->clip->x[i] = (ctx->clip->x[i] + ctx->clip->offset[0]) >> 1;
            ctx->clip->y[i] = (ctx->clip->y[i] + ctx->clip->offset[1]) >> 1;
            ctx->clip->z[i] = (ctx->clip->z[i] + ctx->clip->offset[2]) >> 1;
        }
        gte_write_data(ctx->gte, 9, (s32)ctx->clip->x[i]);
        gte_write_data(ctx->gte, 10, (s32)ctx->clip->y[i]);
        gte_write_data(ctx->gte, 11, (s32)ctx->clip->z[i]);
        gte_execute(ctx->gte, 0x4a498012u);
        x = (s32)gte_read_data(ctx->gte, 9);
        y = (s32)gte_read_data(ctx->gte, 10);
        z = (s32)gte_read_data(ctx->gte, 11);
        prev = *order++;
        dst = &input[prev];
        dst->x = x;
        dst->y = y;
        dst->z = z;
        depth += z;
        if (ctx->clip->attributes & 1) dst->uv = ctx->clip->uv[i];
        if (ctx->clip->attributes & 2) dst->color = ctx->clip->colors[i];
    }
    if (flags & 1) {
        s32 y0 = input[0].y - input[1].y;
        s32 z0 = input[0].z - input[1].z;
        s32 z2 = input[2].z - input[1].z;
        s32 y2 = input[2].y - input[1].y;
        s32 x0 = input[0].x - input[1].x;
        s32 x2 = input[2].x - input[1].x;
        s32 nx = y0 * z2 - y2 * z0;
        s32 ny = x2 * z0 - x0 * z2;
        s32 nz = x0 * y2 - x2 * y0;
        x2 = nx * input[1].x + ny * input[1].y + nz * input[1].z;
        if (x2 > 0) return;
    }
    /* Only triangles and quads enter the clipper. Keep signed truncation
     * toward zero even when the face straddles the eye. */
    if (count == 4) depth /= 4;
    else {
        /* High word of the signed product with ceil(2^32 / 3), then
         * correct its downward rounding for negative sums (MIPS MULT/MFHI). */
        depth = (s32)(((int64_t)depth * 0x55555556) >> 32) - (depth >> 31);
    }
    if (ctx->clip->mode != 1) depth >>= 5;
    else depth >>= 6;
    depth += ctx->clip->depth_bias;
    if (depth < 0) depth = 0;
    for (i = 0; i < count; i++) {
        ClipVertex *v = &input[i];
        if ((v->x < 0 ? -v->x : v->x) > 8192) return;
        if ((v->y < 0 ? -v->y : v->y) > 8192) return;
        if ((v->z < 0 ? -v->z : v->z) > 8192) return;
        v->x = (s32)v->x * 4;
        v->y = (s32)v->y * 4;
        v->z = (s32)v->z * 4;
    }
    near *= 4;

    /* Each plane starts with the previous vertex. Five passes on a
     * fully inside polygon rotate a quad by one, a triangle by two.
     * Append only the wrapped prefix; preserve the exact projection
     * order, including the final GTE FIFO and packet triangulation. */
    for (i = 0; i < count; ++i) {
        const ClipVertex *v = &input[i];
        if (v->z < near) break;
        const s32 x = screen * v->x, y = screen * v->y;
        const s32 h = horizontal * v->z, vlim = vertical * v->z;
        if (h < x || h < -x || vlim < y || vlim < -y) break;
    }
    if (i == count) {
        input[count] = input[0];
        if (count == 4) {
            input[5] = input[1];
            input[6] = input[2];
            output = input + 3;
        } else {
            output = input + 1;
        }
        produced = count;
        goto project;
    }

    /* Near, right, left, bottom, top. Carry each signed distance forward:
     * adjacent edges share it. Starting with the previous vertex preserves
     * the winding and the rotation even on passes without intersections. */
    for (int plane = 0; plane < 5; ++plane) {
        if (plane) {
            count = produced;
            produced = 0;
            swap = output;
            output = input;
            input = swap;
        }
        if (!count) break;
        const s32 extent = plane < 3 ? horizontal : vertical;
        const s32 scale = plane & 1 ? -screen : screen;
        prev = count - 1;
        s32 last = input[prev].z - near;
        if (plane) last = extent * input[prev].z + scale * (plane < 3 ? input[prev].x : input[prev].y);
        for (i = 0; i < count; prev = i++) {
            s32 distance = input[i].z - near;
            if (plane) distance = extent * input[i].z + scale * (plane < 3 ? input[i].x : input[i].y);
            if (last >= 0) output[produced++] = input[prev];
            const s32 before = last;
            last = distance;
            if ((before ^ distance) >= 0) continue;

            /* Always interpolate from greater Z, with the current vertex
             * winning ties. Keep the original signed division and wrap of
             * the 8-bit shift (opposite signs for left and top). */
            const bool descending = input[prev].z > input[i].z;
            const int a = descending ? prev : i, b = descending ? i : prev;
            const s32 da = descending ? before : distance;
            const s32 db = descending ? distance : before;
            const bool reverse = plane == 2 || plane == 4;
            const s32 numerator = (s32)((reverse ? (u32)da : 0u - (u32)da) << 8);
            const s32 fraction = numerator / (reverse ? da - db : db - da);
            output[produced].x = input[a].x + (((input[b].x - input[a].x) * fraction) >> 8);
            output[produced].y = input[a].y + (((input[b].y - input[a].y) * fraction) >> 8);
            output[produced].z = input[a].z + (((input[b].z - input[a].z) * fraction) >> 8);
            if (ctx->clip->attributes & 1) {
                output[produced].uv.bytes.u = input[a].uv.bytes.u + (((input[b].uv.bytes.u - input[a].uv.bytes.u) * fraction) >> 8);
                output[produced].uv.bytes.v = input[a].uv.bytes.v + (((input[b].uv.bytes.v - input[a].uv.bytes.v) * fraction) >> 8);
            }
            if (ctx->clip->attributes & 2) {
                output[produced].color.r = input[a].color.r + (((input[b].color.r - input[a].color.r) * fraction) >> 8);
                output[produced].color.g = input[a].color.g + (((input[b].color.g - input[a].color.g) * fraction) >> 8);
                output[produced].color.b = input[a].color.b + (((input[b].color.b - input[a].color.b) * fraction) >> 8);
            }
            produced++;
        }
    }

project:;
    uint16_t clip_sz[32] = {0};
#define CLIP_SZ(v) ((v) - output < 32 ? clip_sz[(v) - output] : 0)
    tx = (s32)gte_read_ctrl(ctx->gte, 5);
    ty = (s32)gte_read_ctrl(ctx->gte, 6);
    tz = (s32)gte_read_ctrl(ctx->gte, 7);
    gte_write_data(ctx->gte, 0, 0);
    gte_write_data(ctx->gte, 1, 0);
    for (i = 0; i < produced; i++) {
        gte_write_ctrl(ctx->gte, 5, (s32)output[i].x);
        gte_write_ctrl(ctx->gte, 6, (s32)output[i].y);
        gte_write_ctrl(ctx->gte, 7, (s32)output[i].z);
        gte_execute(ctx->gte, 0x4a180001u);
        u32 xy = gte_read_data(ctx->gte, 14);
        memcpy(&output[i].sx, &xy, sizeof xy);
        if (ctx->depth_hook && i < (int)(sizeof clip_sz / sizeof *clip_sz))
            clip_sz[i] = (uint16_t)gte_read_data(ctx->gte, 19);
    }
    gte_write_ctrl(ctx->gte, 5, tx);
    gte_write_ctrl(ctx->gte, 6, ty);
    gte_write_ctrl(ctx->gte, 7, tz);
    i = 0;
    prev = produced - 1;
    while (produced >= 4) {
        ClipVertex *va = &output[prev];
        ClipVertex *vb = &output[i];
        switch (ctx->clip->attributes & 3) {
        case 0: {
            POLY_F4 *p = (POLY_F4 *)ctx->packets;
            *(CVECTOR *)&p->r0 = ctx->clip->colors[0];
            p->x0 = va->sx;
            p->y0 = va->sy;
            p->x1 = vb->sx;
            p->y1 = vb->sy;
            p->x2 = va[-1].sx;
            p->y2 = va[-1].sy;
            p->x3 = vb[1].sx;
            p->y3 = vb[1].sy;
            setPolyF4(p);
            if (flags & 4) setSemiTrans(p, 1);
            LINK_PRIM(&ctx->ot[depth], p, depth << 2);
            ADVANCE_PRIM(p, "$5");
            break;
        }
        case 1: {
            POLY_FT4 *p = (POLY_FT4 *)ctx->packets;
            *(CVECTOR *)&p->r0 = ctx->clip->colors[0];
            p->u0 = va->uv.bytes.u;
            p->v0 = va->uv.bytes.v;
            p->u1 = vb->uv.bytes.u;
            p->v1 = vb->uv.bytes.v;
            p->u2 = va[-1].uv.bytes.u;
            p->v2 = va[-1].uv.bytes.v;
            p->u3 = vb[1].uv.bytes.u;
            p->v3 = vb[1].uv.bytes.v;
            p->clut = ctx->clip->clut;
            p->tpage = ctx->clip->tpage;
            p->x0 = va->sx;
            p->y0 = va->sy;
            p->x1 = vb->sx;
            p->y1 = vb->sy;
            p->x2 = va[-1].sx;
            p->y2 = va[-1].sy;
            p->x3 = vb[1].sx;
            p->y3 = vb[1].sy;
            setPolyFT4(p);
            if (flags & 4) setSemiTrans(p, 1);
            ship_renderer_depth(ctx, p, CLIP_SZ(va), CLIP_SZ(vb), CLIP_SZ(va - 1), CLIP_SZ(vb + 1), 4);
            LINK_PRIM(&ctx->ot[depth], p, depth << 2);
            ADVANCE_PRIM(p, "$5");
            break;
        }
        case 2: {
            POLY_G4 *p = (POLY_G4 *)ctx->packets;
            *(CVECTOR *)&p->r0 = va->color;
            *(CVECTOR *)&p->r1 = vb->color;
            *(CVECTOR *)&p->r2 = va[-1].color;
            *(CVECTOR *)&p->r3 = vb[1].color;
            p->x0 = va->sx;
            p->y0 = va->sy;
            p->x1 = vb->sx;
            p->y1 = vb->sy;
            p->x2 = va[-1].sx;
            p->y2 = va[-1].sy;
            p->x3 = vb[1].sx;
            p->y3 = vb[1].sy;
            setPolyG4(p);
            if (flags & 4) setSemiTrans(p, 1);
            LINK_PRIM(&ctx->ot[depth], p, depth << 2);
            ADVANCE_PRIM(p, "$5");
            break;
        }
        case 3: {
            POLY_GT4 *p = (POLY_GT4 *)ctx->packets;
            *(CVECTOR *)&p->r0 = va->color;
            *(CVECTOR *)&p->r1 = vb->color;
            *(CVECTOR *)&p->r2 = va[-1].color;
            *(CVECTOR *)&p->r3 = vb[1].color;
            p->u0 = va->uv.bytes.u;
            p->v0 = va->uv.bytes.v;
            p->u1 = vb->uv.bytes.u;
            p->v1 = vb->uv.bytes.v;
            p->u2 = va[-1].uv.bytes.u;
            p->v2 = va[-1].uv.bytes.v;
            p->u3 = vb[1].uv.bytes.u;
            p->v3 = vb[1].uv.bytes.v;
            p->clut = ctx->clip->clut;
            p->tpage = ctx->clip->tpage;
            p->x0 = va->sx;
            p->y0 = va->sy;
            p->x1 = vb->sx;
            p->y1 = vb->sy;
            p->x2 = va[-1].sx;
            p->y2 = va[-1].sy;
            p->x3 = vb[1].sx;
            p->y3 = vb[1].sy;
            setPolyGT4(p);
            if (flags & 4) setSemiTrans(p, 1);
            ship_renderer_depth(ctx, p, CLIP_SZ(va), CLIP_SZ(vb), CLIP_SZ(va - 1), CLIP_SZ(vb + 1), 4);
            LINK_PRIM(&ctx->ot[depth], p, depth << 2);
            ADVANCE_PRIM(p, "$5");
            break;
        }
        }
        prev--;
        i++;
        produced -= 2;
    }
    if (produced == 3) {
        switch (ctx->clip->attributes & 3) {
        case 0: {
            POLY_F3 *p = (POLY_F3 *)ctx->packets;
            *(CVECTOR *)&p->r0 = ctx->clip->colors[0];
            p->x0 = output[prev].sx;
            p->y0 = output[prev].sy;
            p->x1 = output[i].sx;
            p->y1 = output[i].sy;
            p->x2 = output[prev - 1].sx;
            p->y2 = output[prev - 1].sy;
            setPolyF3(p);
            if (flags & 4) setSemiTrans(p, 1);
            LINK_PRIM(&ctx->ot[depth], p, depth << 2);
            ADVANCE_PRIM(p, "$4");
            break;
        }
        case 1: {
            POLY_FT3 *p = (POLY_FT3 *)ctx->packets;
            ClipVertex *va = &output[prev];
            *(CVECTOR *)&p->r0 = ctx->clip->colors[0];
            p->u0 = output[prev].uv.bytes.u;
            p->v0 = output[prev].uv.bytes.v;
            p->u1 = output[i].uv.bytes.u;
            p->v1 = output[i].uv.bytes.v;
            p->u2 = output[prev - 1].uv.bytes.u;
            p->v2 = output[prev - 1].uv.bytes.v;
            p->clut = ctx->clip->clut;
            p->tpage = ctx->clip->tpage;
            p->x0 = va->sx;
            p->y0 = va->sy;
            p->x1 = output[i].sx;
            p->y1 = output[i].sy;
            p->x2 = va[-1].sx;
            p->y2 = va[-1].sy;
            setPolyFT3(p);
            if (flags & 4) setSemiTrans(p, 1);
            ship_renderer_depth(ctx, p, CLIP_SZ(&output[prev]), CLIP_SZ(&output[i]), CLIP_SZ(&output[prev - 1]), 0, 3);
            LINK_PRIM(&ctx->ot[depth], p, depth << 2);
            ADVANCE_PRIM(p, "$4");
            break;
        }
        case 2: {
            POLY_G3 *p = (POLY_G3 *)ctx->packets;
            *(CVECTOR *)&p->r0 = output[prev].color;
            *(CVECTOR *)&p->r1 = output[i].color;
            *(CVECTOR *)&p->r2 = output[prev - 1].color;
            p->x0 = output[prev].sx;
            p->y0 = output[prev].sy;
            p->x1 = output[i].sx;
            p->y1 = output[i].sy;
            p->x2 = output[prev - 1].sx;
            p->y2 = output[prev - 1].sy;
            setPolyG3(p);
            if (flags & 4) setSemiTrans(p, 1);
            LINK_PRIM(&ctx->ot[depth], p, depth << 2);
            ADVANCE_PRIM(p, "$4");
            break;
        }
        case 3: {
            POLY_GT3 *p = (POLY_GT3 *)ctx->packets;
            ClipVertex *va = &output[prev];
            *(CVECTOR *)&p->r0 = output[prev].color;
            *(CVECTOR *)&p->r1 = output[i].color;
            *(CVECTOR *)&p->r2 = output[prev - 1].color;
            p->u0 = output[prev].uv.bytes.u;
            p->v0 = output[prev].uv.bytes.v;
            p->u1 = output[i].uv.bytes.u;
            p->v1 = output[i].uv.bytes.v;
            p->u2 = output[prev - 1].uv.bytes.u;
            p->v2 = output[prev - 1].uv.bytes.v;
            p->clut = ctx->clip->clut;
            p->tpage = ctx->clip->tpage;
            p->x0 = output[prev].sx;
            p->y0 = va->sy;
            p->x1 = output[i].sx;
            p->y1 = output[i].sy;
            p->x2 = output[prev - 1].sx;
            p->y2 = va[-1].sy;
            setPolyGT3(p);
            if (flags & 4) setSemiTrans(p, 1);
            ship_renderer_depth(ctx, p, CLIP_SZ(&output[prev]), CLIP_SZ(&output[i]), CLIP_SZ(&output[prev - 1]), 0, 3);
            LINK_PRIM(&ctx->ot[depth], p, depth << 2);
            ADVANCE_PRIM(p, "$4");
            break;
        }
        }
    }
}
#undef CLIP_SZ
