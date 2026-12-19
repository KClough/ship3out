#include "renderer.h"
#include "asset.h"
#include "billboard_shape.h"
#include "wipe/scene.h"
#include "wipe/model_record.h"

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

static inline __attribute__((always_inline)) void emit_model_packet(
    ShipRenderer *ctx, const ShipModelSettings *settings, const uint8_t *record,
    unsigned kind, unsigned flags, uint32_t xy0, uint32_t xy1, uint32_t xy2,
    const ShipModelVertex *d)
{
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
    const uint8_t *colors = record + color_offsets[kind];
    const uint32_t color = !gouraud && settings->override_color ? settings->color : ship_asset_u32(colors);
    payload[0].word = (color & 0xffffffu) | ((uint32_t)(codes[kind] | ((flags & 4) >> 1)) << 24);
    payload[1].word = xy0;
    payload[stride + 1].word = xy1;
    payload[2 * stride + 1].word = xy2;
    if (quad) payload[3 * stride + 1].word = d->sxy;
    if (gouraud) {
        payload[stride].word = ship_asset_u32(colors + 4);
        payload[2 * stride].word = ship_asset_u32(colors + 8);
        if (quad) payload[3 * stride].word = ship_asset_u32(colors + 12);
    }
    if (textured) {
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
    ShipOrderingTag *bucket = &ctx->ot[settings->depth_bias + (gte_read_data(ctx->gte, 7) >> 6)];
#ifdef SHIP_PSX
    /* One read and two writes. Assigning the 24-bit link and 8-bit
     * length as bitfields makes GCC reread both DMA headers. */
    _Static_assert(sizeof *bucket == sizeof(uint32_t), "PSX DMA tag");
    ShipPacketWord *head = (ShipPacketWord *)bucket;
    const uint32_t prev = head->word;
    ((ShipPacketWord *)packet)->word = (prev & 0xffffffu) | ((uint32_t)lengths[kind] << 24);
    head->word = (prev & 0xff000000u) | ((uintptr_t)packet & 0xffffffu);
#else
    setlen(packet, lengths[kind]);
    ship_renderer_link(bucket, packet);
#endif
    ctx->packets = (uint8_t *)packet + sizes[kind];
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
    for (; count >= 2; count -= 2, ++pair, out += 2) {
        /* Native pairs are three adjacent words: XY0, Z0/Z1, XY1.
         * Extract signed halves only when applying world translation. */
#ifdef SHIP_PSX
        const uint8_t *p = __builtin_assume_aligned(*pair, 4);
        const uint32_t first = model_native_word(p);
        const uint32_t zz = model_native_word(p + 4);
        const uint32_t second = model_native_word(p + 8);
        const int16_t x0 = first, y0 = first >> 16, z0 = zz;
        const int16_t x1 = second, y1 = second >> 16, z1 = zz >> 16;
#else
        const int16_t *p = *pair;
        const int16_t x0 = p[0], y0 = p[1], z0 = p[2];
        const int16_t x1 = p[4], y1 = p[5], z1 = p[3];
#endif
        ship_gte_vector(g, 0, (int32_t)(x0 + tx) >> track,
                        (int32_t)(y0 + ty) >> track, (int32_t)(z0 + tz) >> track);
        gte_execute(g, SHIP_GTE_RTPS);
        const uint32_t xy = (uint16_t)((int32_t)(x1 + tx) >> track) |
                            ((uint32_t)((int32_t)(y1 + ty) >> track) << 16);
        const uint32_t z = (uint16_t)((int32_t)(z1 + tz) >> track);
        uint32_t depth;
        out[0].sxy = projection_result(g, xy, z, &depth);
        out[0].depth = depth << track;
        gte_write_data(g, 0, xy);
        gte_write_data(g, 1, z);
        gte_execute(g, SHIP_GTE_RTPS);
        out[0].outside = ship_vertex_outside(width, height, out[0].sx, out[0].sy);
        common &= out[0].outside;
        out[1].sxy = projection_result(g, common, 0, &depth);
        out[1].depth = depth << track;
        out[1].outside = ship_vertex_outside(width, height, out[1].sx, out[1].sy);
        common &= out[1].outside;
    }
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
    const uint8_t *indices = record + ship_model_indices[kind];
    clip->vertices = model->vertices;
    memcpy(clip->indices, indices, 4);
    clip->attributes = textured | (gouraud << 1);
    clip->flags = flags;
    clip->count = corners;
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
    const ShipModelVertex *workspace, const uint8_t *record, unsigned kind, unsigned near_limit)
{
    Gte *g = ctx->gte;
    unsigned flags = record[1];
    const bool textured = !(kind & 1);
    const bool quad = (kind - 1) & 2;
    const unsigned corners = quad ? 4 : 3;
    const uint32_t indices = ship_asset_u32(record + ship_model_indices[kind]);
    const ShipModelVertex *a = &workspace[indices & 255];
    const ShipModelVertex *b = &workspace[(indices >> 8) & 255];
    const ShipModelVertex *c = &workspace[(indices >> 16) & 255];
    const ShipModelVertex *d = quad ? &workspace[indices >> 24] : NULL;
    /* COP2 register numbers are instruction operands. Keep them
     * constant so a face doesn't need seven register dispatches. */
    const uint32_t xy0 = a->sxy, xy1 = b->sxy, xy2 = c->sxy;
    gte_write_data(g, 12, xy0);
    gte_write_data(g, 13, xy1);
    gte_write_data(g, 14, xy2);
    gte_execute(g, 0x4b400006u);
    unsigned outside = a->outside & b->outside & c->outside;
    if (quad) outside &= d->outside;
    if (outside) return;
    const uint8_t *before = settings->verify_projection ? ctx->packets : NULL;
    const unsigned z0 = a->depth, z1 = b->depth, z2 = c->depth;
    bool near = (z0 < near_limit) | (z1 < near_limit) | (z2 < near_limit);
    if (quad) {
        const unsigned z3 = d->depth;
        near |= z3 < near_limit;
        gte_write_data(g, 16, z0);
        gte_write_data(g, 17, z1);
        gte_write_data(g, 18, z2);
        gte_write_data(g, 19, z3);
    } else {
        gte_write_data(g, 17, z0);
        gte_write_data(g, 18, z1);
        gte_write_data(g, 19, z2);
    }
    if (near) {
        clip_model_face(ctx, model, settings, record);
    } else {
        bool backface = (flags & 1) && (int32_t)gte_read_data(g, 24) < 0;
        if (!textured || !backface) {
            if (corners == 3) gte_execute(g, SHIP_GTE_AVSZ3);
            else gte_execute(g, SHIP_GTE_AVSZ4);
            if (!backface) {
                emit_model_packet(ctx, settings, record, kind, flags, xy0, xy1, xy2, d);
            }
        }
    }
    if (before && before != ctx->packets)
        observe_model_face(settings, record, workspace, near, before);
}

int32_t ship_renderer_model(ShipRenderer *ctx, const ShipModel *model,
                            ShipModelVertex *workspace, const ShipModelSettings *settings)
{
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
        common = settings->track_space ? project_pairs(ctx, workspace, pair, count, settings, true)
                                       : project_pairs(ctx, workspace, pair, count, settings, false);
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
        workspace[i].sxy = projection_result(g, 0, 0, &depth);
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
#ifdef SHIP_PSX
        /* The native loader pads vertex pairs to 12 bytes and the eight
         * supported face strides are all multiples of four. */
        record = __builtin_assume_aligned(record, 4);
#endif
        unsigned kind = record[0];
        switch (kind) {
        case 1: render_model_face(ctx, model, settings, workspace, record, 1, near_limit); break;
        case 2: render_model_face(ctx, model, settings, workspace, record, 2, near_limit); break;
        case 3: render_model_face(ctx, model, settings, workspace, record, 3, near_limit); break;
        case 4: render_model_face(ctx, model, settings, workspace, record, 4, near_limit); break;
        case 5: render_model_face(ctx, model, settings, workspace, record, 5, near_limit); break;
        case 6: render_model_face(ctx, model, settings, workspace, record, 6, near_limit); break;
        case 7: render_model_face(ctx, model, settings, workspace, record, 7, near_limit); break;
        case 8: render_model_face(ctx, model, settings, workspace, record, 8, near_limit); break;
        default: return kind ? (int32_t)kind : -1;
        }
        record += ship_model_stride[kind];
    } while (--remaining > 0);
    return 0;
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
