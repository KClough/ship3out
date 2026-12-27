/* Run identical geometry through the original MIPS or the explicit C
 * renderer. The oracle executes the EXE, not the archived partial C. */
#include "renderer.h"
#include "wipe/gpu.h"
#include "wipe/scene.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const u8 triangle_subdivision_levels[32], triangle_subdivision_vertex_indices[36];

enum { OT_COUNT = 256, QUADS = 64, SPLIT = 192, PACKETS = 16384 };
typedef struct {
    ShipRenderer ctx;
    Gte gte;
    ShipOrderingTag ot[OT_COUNT];
    POLY_FT4 quads[QUADS];
    POLY_FT3 split[SPLIT];
    _Alignas(8) uint8_t packets[PACKETS];
    ShipClipInput clip;
    ShipTrackVertex track_workspace[64];
    ShipTriangleWorkspace triangle_workspace;
    ShipTrackPoint points[6];
    ShipTrackFace faces[2];
    ShipRenderTriangle triangle;
    uint8_t texture_table[1008];
    int16_t model_points[128][6];
    ShipModelVertex model_workspace[256];
    uint8_t model_record[72];
    ShipModelMatrix model_matrix;
    uint8_t billboards[52][28];
    ShipBillboardProjection projections[49];
} Fixture;

static uint16_t vram[VRAM_W * VRAM_H];
static uint8_t display[320 * 240 * 3];
static FILE *result;
static unsigned total_words, total_packets, scenarios;

static void emit_word(uint32_t value)
{
    assert(fwrite(&value, sizeof value, 1, result) == 1);
}

static void prepare(Fixture *f, unsigned position, unsigned selector,
                    unsigned material, bool reversed)
{
    static const int depths[8] = { 192, 256, 1024, 4096, 512, 2048, 128, 4096 };
    memset(f, 0, sizeof *f);
    f->ctx = (ShipRenderer){
        .gte = &f->gte, .ot = f->ot, .packets = f->packets,
        .quads = f->quads, .split = f->split, .clip = &f->clip,
        .track_workspace = f->track_workspace,
        .triangle_workspace = &f->triangle_workspace,
        .width = 319, .height = 239,
        .screen = 320, .horizontal = 320, .vertical = 240, .near = 64,
        .quad_order = {{0, 1, 3, 2}}, .tri_order = {{0, 1, 2, 0}}
    };
    gte_reset(&f->gte);
    f->gte.rt[0][0] = f->gte.rt[1][1] = f->gte.rt[2][2] = 4096;
    f->gte.ofx = 160 * 65536;
    f->gte.ofy = 120 * 65536;
    f->gte.h = 160;
    f->gte.zsf3 = 1365;
    f->gte.zsf4 = 1024;
    if (position == 4) f->ctx.translation[0] = -1600;
    if (position == 5) f->ctx.translation[1] = 1600;
    for (unsigned i = 0; i < OT_COUNT; ++i) {
        f->ot[i].tag = 0xffffffu;
    }
    for (unsigned i = 0; i < QUADS; ++i) { setPolyFT4(&f->quads[i]); }
    for (unsigned i = 0; i < SPLIT; ++i) { setPolyFT3(&f->split[i]); }
    for (unsigned i = 0; i < 6; ++i)
        f->points[i] = (ShipTrackPoint){ ((int)(i / 2) - 1) * 80,
                                        (i & 1) ? 48 : -48, depths[position] };
    if (position == 6) f->points[0].z = 16;
    f->faces[0] = (ShipTrackFace){ .point = {2, 3, 1, 0}, .texture = 0,
                                  .color = {160, 128, 96, 0} };
    f->faces[1] = (ShipTrackFace){ .point = {4, 5, 3, 2}, .texture = 1,
                                  .flags = 4, .color = {96, 192, 128, 0} };
    /* Whole tile, four quarters and sixteen sixteenths, for both texture
     * variants. Distinct odd UVs expose the renderer's floor rounding. */
    for (unsigned group = 0; group < 4; ++group)
        for (unsigned tile = 0; tile < 21; ++tile) {
            uint16_t words[6] = {0x0108, 0, (uint16_t)(tile % 16),
                (uint16_t)(31u + (tile % 8u) * 256u),
                (uint16_t)(31u * 256u + tile % 8u), 0x1f1f};
            memcpy(f->texture_table + group * 252 + tile * 12, words, sizeof words);
        }
    f->triangle = (ShipRenderTriangle){
        .point = { &f->points[0], &f->points[4], &f->points[3] },
        .color = {{128, 96, 64, 0}, {80, 160, 192, 0}, {192, 64, 160, 0}},
        .uv = {0, 31, 0x1f10}, .texture = 0x0108,
        .flags = (uint8_t)((material << 6) | ((position & 3) << 4) | 1 |
                           ((position & 1) ? 4 : 0)),
        .visible = position != 7
    };
    if (reversed) {
        f->triangle.point[1] = &f->points[3];
        f->triangle.point[2] = &f->points[4];
    }
    memcpy(f->triangle_workspace.subdivision, triangle_subdivision_levels, 32);
    memcpy(f->triangle_workspace.indices, triangle_subdivision_vertex_indices, 36);
    (void)selector;
}


static void capture(Fixture *f, bool triangles)
{
    for (unsigned i = 0; i < 32; ++i) emit_word(gte_read_data(&f->gte, i));
    for (unsigned i = 0; i < 32; ++i) emit_word(gte_read_ctrl(&f->gte, i));
    ShipClipInput *c = &f->clip;
    assert(fwrite(&c->mode, 20, 1, result) == 1);
    assert(fwrite(c->indices, 4, 1, result) == 1);
    assert(fwrite(c->colors, 16, 1, result) == 1);
    assert(fwrite(c->uv, 8, 1, result) == 1);
    assert(fwrite(c->x, 32, 1, result) == 1);
    if (triangles)
        assert(fwrite(&f->triangle_workspace, sizeof f->triangle_workspace, 1, result) == 1);
    else
        assert(fwrite(f->track_workspace, 17 * sizeof(ShipTrackVertex), 1, result) == 1);
    gpu_set_colour((ColourMode)(scenarios % 3));
    gpu_gp1(0);
    gpu_gp1(0x03000000);
    gpu_gp1(0x08000009);
    gpu_gp1(0x0703c000);
    /* Fill dimensions are masked to 10/9 bits: 1024x512 would be an
     * empty fill. Round 1023 up to 1024, then clear the last row separately. */
    gpu_gp0(0x02000000); gpu_gp0(0); gpu_gp0(0x01ff03ff);
    gpu_gp0(0x02000000); gpu_gp0(511u << 16); gpu_gp0(0x000103ff);
    gpu_gp0(0xe1000200); gpu_gp0(0xe2000000); gpu_gp0(0xe3000000);
    gpu_gp0(0xe407ffff); gpu_gp0(0xe5000000); gpu_gp0(0xe6000000);
    gpu_gp0(0xa0000000); gpu_gp0(512); gpu_gp0(0x00200020);
    for (unsigned i = 0; i < 512; ++i) gpu_gp0(0x4a954a95);
    for (unsigned bucket = 0; bucket < OT_COUNT; ++bucket) {
        uintptr_t next = f->ot[bucket].tag;
        while (next != 0xffffffu) {
            uint32_t words[12];
            unsigned length;
            const OT_TYPE *tag = (const OT_TYPE *)next;
            length = (unsigned)tag->len;
            memcpy(words, tag + 1, length * 4);
            next = tag->tag;
            assert(length <= 12);
            unsigned code = words[0] >> 24;
            /* Only semantic capture omits GPU-ignored Gouraud continuation
             * high bytes. Feed the original packet to the rasterizer; this
             * is not an exclusion for arbitrary RAM words or GTE state. */
            unsigned step = (code & 4) ? 3 : 2;
            emit_word(bucket); emit_word(length);
            for (unsigned i = 0; i < length; ++i) {
                uint32_t semantic = words[i];
                if ((code & 0xf0) == 0x30 && i && i % step == 0)
                    semantic &= 0xffffff;
                emit_word(semantic);
                gpu_gp0(words[i]);
            }
            total_words += length;
            ++total_packets;
        }
    }
    emit_word(UINT32_MAX);
    gpu_copy_vram(vram);
    uint64_t hash = UINT64_C(14695981039346656037);
    for (unsigned i = 0; i < VRAM_W * VRAM_H; ++i)
        hash = (hash ^ vram[i]) * UINT64_C(1099511628211);
    assert(fwrite(&hash, sizeof hash, 1, result) == 1);
    gpu_scanout();
    gpu_copy_display(display, 320 * 3);
    hash = UINT64_C(14695981039346656037);
    for (unsigned i = 0; i < sizeof display; ++i)
        hash = (hash ^ display[i]) * UINT64_C(1099511628211);
    assert(fwrite(&hash, sizeof hash, 1, result) == 1);
    ++scenarios;
}

static void model_cases(Fixture *f, const char *smoke_path)
{
    static const uint8_t index_offsets[9] = {0,4,16,4,16,4,12,4,16};
    static const uint8_t color_offsets[9] = {0,8,20,8,20,8,16,8,20};
    for (unsigned entry = 0; entry < 4; ++entry)
        for (unsigned kind = 0; kind <= 9; ++kind)
            for (unsigned position = 0; position < 15; ++position)
                for (unsigned flags = 0; flags < 8; ++flags) {
                    prepare(f, 2, 0, 0, false);
                    unsigned vertices = position == 10 ? 129 : position == 11 ? 256 : position == 14 ? 128 : 4;
                    unsigned primitives = position == 12 ? 0 : position == 13 ? 2 : 1;
                    ShipModelSettings settings = {.depth_bias = entry == 0 ? 0 : entry == 2 ? 5 : 20,
                        .track_space = entry == 3, .override_color = entry == 2,
                        .color = position == 9 ? 0 : 0x6090c0};
                    int depth = position == 1 ? 200 : position == 2 ? (entry == 3 ? 1699 : 249) :
                        position == 3 ? (entry == 3 ? 1700 : 250) : 2048;
                    for (unsigned i = 0; i < 256; ++i) {
                        int16_t *p = f->model_points[i / 2];
                        p[(i & 1) ? 4 : 0] = (i & 1) ? 120 : -120;
                        p[(i & 1) ? 5 : 1] = (i & 2) ? 80 : -80;
                        p[(i & 1) ? 3 : 2] = depth;
                    }
                    if (position == 4) f->model_points[0][2] = 16;
                    if (position == 5) settings.translation[0] = -16000;
                    if (position == 6) settings.translation[1] = 16000;
                    if (position == 7) f->model_points[0][0] = -32000;
                    if (position == 8) vertices = 3;
                    f->model_matrix = (ShipModelMatrix){.rotation = {4096,0,4096,0,4096},
                        .translation = {settings.translation[0],settings.translation[1],0}};
                    memset(f->model_record, 0, sizeof f->model_record);
                    f->model_record[0] = kind; f->model_record[1] = flags;
                    if (kind && kind <= 8) {
                        uint16_t texture[6] = {0,0x108,0,31,0x1f00,0x1f1f};
                        memcpy(f->model_record + 4, texture, sizeof texture);
                        if (kind == 6) {
                            uint16_t gt3[5] = {0x108,0,31,0x1f00,0};
                            memcpy(f->model_record + 2, gt3, sizeof gt3);
                        }
                        uint8_t indices[4] = {0,1,2,3};
                        if (flags & 2) { indices[1] = 2; indices[2] = 1; }
                        memcpy(f->model_record + index_offsets[kind], indices, 4);
                        const uint32_t colors[4] = {0xa06090c0,0xb0c08060,0xc09060d0,0xd050b0c0};
                        unsigned corners = kind == 3 || kind == 4 || kind >= 7 ? 4 : 3;
                        memcpy(f->model_record + color_offsets[kind], colors, kind >= 5 ? corners * 4 : 4);
                    }
                    if (primitives == 2 && kind && kind <= 8) {
                        static const uint8_t strides[9] = {0,12,24,12,24,20,28,24,36};
                        memcpy(f->model_record + strides[kind], f->model_record, strides[kind]);
                        f->model_record[strides[kind] + color_offsets[kind]] ^= 0x7f;
                    }
                    ShipModel model = {.vertices = f->model_points, .primitives = f->model_record,
                        .matrix = settings.track_space ? NULL : &f->model_matrix,
                        .vertex_count = vertices, .primitive_count = primitives};
                    emit_word(scenarios);
                    int32_t status;
                    Gte short_gte = f->gte;
                    ShipClipInput short_clip = f->clip;
                    ShipModelVertex shared[128] = {0};
                    ShipRenderer scratch = f->ctx;
                    scratch.gte = &short_gte;
                    scratch.clip = &short_clip;
                    scratch.shared = (uint32_t *)shared;
                    scratch.scratch_only = true;
                    status = ship_renderer_model(&f->ctx, &model, f->model_workspace, &settings);
                    if (vertices <= 128) {
                        ship_renderer_model(&scratch, &model, shared, &settings);
                        assert(!memcmp(shared, f->model_workspace, (3 + SCENE_PARTICLE_COUNT) * sizeof(uint32_t)));
                        assert(scratch.packets == f->packets);
                    }
                    emit_word(status);
                    assert(fwrite(f->model_workspace, sizeof f->model_workspace, 1, result) == 1);
                    memset(f->track_workspace, 0, sizeof f->track_workspace);
                    capture(f, false);
                    if (smoke_path && entry == 0 && kind == 7 && position == 1 && flags == 0)
                        assert(gpu_write_ppm(smoke_path));
                }
}

static void billboard_cases(Fixture *f)
{
    static const unsigned counts[] = {1,2,48,49,52};
    static const int32_t angles[] = {0,1,511,1024,-1025,4095,8193};
    for (unsigned mode = 0; mode < 11; ++mode)
        for (unsigned n = 0; n < sizeof counts / sizeof counts[0]; ++n)
            for (unsigned a = 0; a < sizeof angles / sizeof angles[0]; ++a) {
                prepare(f, 2, 0, 0, false);
                f->ctx.translation[0] = 16; f->ctx.translation[1] = -32; f->ctx.translation[2] = 64;
                int32_t aspect = mode == 7 ? 320 : mode == 8 ? -256 : 256;
                int16_t rotation[9] = {4096,0,0,0,4096,0,0,0,4096};
                MATRIX matrix = {0};
                for (unsigned i = 0; i < counts[n]; ++i) {
                    int32_t xyz[3] = {(int)(i % 5) * 32 - 64,0,2048};
                    if (mode == 2) xyz[0] = 32768;
                    if (mode == 3) xyz[2] = 64;
                    if (mode == 4 || (mode == 5 && i + 1 == counts[n])) xyz[0] = -16000;
                    if (mode == 6) xyz[0] = i & 1 ? 32751 : -32784;
                    if (mode == 9) xyz[0] = i & 1 ? 65520 : -65553;
                    if (mode == 10) xyz[0] = i & 1 ? 65519 : -65552;
                    memcpy(f->billboards[i], xyz, 12);
                    int16_t shape[4] = {480,320,mode == 1 ? 0 : (int16_t)0x8000,(int16_t)(i * 13)};
                    memcpy(f->billboards[i] + 12, shape, 8);
                }
                emit_word(scenarios);
                int32_t status;
                ship_renderer_billboard_view(&f->ctx, rotation, aspect, 160, 32, &matrix);
                for (unsigned i = 0; i < 3; ++i) emit_word(f->ctx.translation[i]);
                /* Setup leaves its matrix and translation in the same output
                 * storage that the projection pass subsequently overwrites. */
                memcpy(f->projections, f->ctx.translation, 12);
                memcpy((uint8_t *)f->projections + 16, &matrix, sizeof matrix);
                status = ship_renderer_billboards(&f->ctx, f->billboards, 28, counts[n], angles[a], aspect, f->projections);
                emit_word(status);
                assert(fwrite(&matrix, sizeof matrix, 1, result) == 1);
                assert(fwrite(f->projections, sizeof f->projections, 1, result) == 1);
                capture(f, false);
            }
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    result = fopen(argv[1], "wb");
    assert(result);
    Fixture *f = malloc(sizeof *f);
    assert(f);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)f > UINT32_MAX);
#endif
    /* Talon's Reach: the next bucket beyond the sky belongs to another allocation. */
    ShipOrderingTag tags[1075] = {0};
    prepare(f, 0, 1, 0, false);
    f->ctx.ot = tags;
    f->gte.tr[2] = (1073 - 15) * 32 - 96;
    ship_renderer_track(&f->ctx, f->points, f->faces, 0, 1, 1, f->texture_table);
    assert(tags[1073].tag);
    f->gte.tr[2] += 32;
    ship_renderer_track(&f->ctx, f->points, f->faces, 0, 1, 1, f->texture_table);
    assert(!tags[1074].tag && f->ctx.quads == f->quads + 2);

    /* Phenitia Park scenery uses AVSZ3 and a different depth bias. */
    prepare(f, 0, 0, 3, false);
    tags[1073].tag = 0;
    f->ctx.ot = tags;
    f->triangle_workspace.subdivision[0] = 0;
    f->gte.tr[2] = (1073 - 20) * 32 + 16 - 96; /* allow for ZSF3 rounding */
    ship_renderer_triangle(&f->ctx, &f->triangle, 0);
    assert(tags[1073].tag == (uintptr_t)f->packets);
    f->gte.tr[2] += 32;
    ship_renderer_triangle(&f->ctx, &f->triangle, 0);
    assert(!tags[1074].tag && f->ctx.packets == f->packets + 2 * sizeof(POLY_GT3));

    for (unsigned triangles = 0; triangles < 2; ++triangles)
        for (unsigned material = 0; material < (triangles ? 4u : 1u); ++material)
            for (unsigned selector = 0; selector < 8; ++selector)
                for (unsigned position = 0; position < 8; ++position)
                    for (unsigned reverse = 0; reverse < (triangles ? 2u : 1u); ++reverse) {
                        prepare(f, position, selector, material, reverse != 0);
                        emit_word(scenarios);
                        if (triangles) {
                            f->clip.mode = 2; f->clip.depth_bias = 20; f->clip.count = 3;
                            Gte gte = f->gte;
                            ShipTriangleWorkspace work = f->triangle_workspace;
                            ShipRenderer scratch = f->ctx;
                            scratch.gte = &gte;
                            scratch.triangle_workspace = &work;
                            scratch.scratch_only = true;
                            ship_renderer_triangle(&scratch, &f->triangle, selector);
                            ship_renderer_triangle(&f->ctx, &f->triangle, selector);
                            assert(!memcmp(&work, &f->triangle_workspace, sizeof work));
                            assert(scratch.packets == f->packets);
                        } else {
                            ship_renderer_track(&f->ctx, f->points, f->faces, 0, 2,
                                                selector, f->texture_table);
                        }
                        emit_word((uint32_t)(f->ctx.quads - f->quads));
                        emit_word((uint32_t)(f->ctx.split - f->split));
                        capture(f, triangles != 0);

                    }
    model_cases(f, argc == 3 ? argv[2] : NULL);
    billboard_cases(f);
    printf("renderer: pointers=%zu; %u scenarios, %u packets, %u GP0 words, "
           "GTE/workspace/clip/OT/VRAM/RGB captured\n",
           sizeof(void *), scenarios, total_packets, total_words);
    assert(fclose(result) == 0);
    free(f);
    return 0;
}
