/* Billboard caller and continuation: native output for the retail capture check. */
#define _POSIX_C_SOURCE 200809L
#include "billboards.h"
#include "wipe/gpu.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECORDS 64
#define OT_COUNT 2048
static QuadRecord *records;
static TrackObject *owners;
static POLY_FT4 *packets;
static ShipOrderingTag *ot;
static QuadTextureResource *textures;
static ViewCamera *camera;
static ViewObject *object;
static TransformObject *transforms;
static Gte *gte;
static u16 vram[VRAM_W * VRAM_H];
static u8 rgb[320 * 240 * 3];
static FILE *capture;
static unsigned gp0_count;
static ShipBillboards scene;
static const QuadTextureResource *texture_table[4];
static Gte native_gte;
void __real_gpu_gp0_list(const u32 *words, int count);
void __wrap_gpu_gp0_list(const u32 *words, int count)
{
    if (capture) {
        assert(fwrite(words, sizeof *words, count, capture) == (size_t)count);
        gp0_count += count;
    }
    __real_gpu_gp0_list(words, count);
}
static void initialize(void)
{
    records = calloc(RECORDS, sizeof *records); owners = calloc(RECORDS, sizeof *owners);
    packets = calloc(49, sizeof *packets); ot = calloc(OT_COUNT, sizeof *ot);
    textures = calloc(4, sizeof *textures); camera = calloc(1, sizeof *camera);
    object = calloc(1, sizeof *object); transforms = calloc(3, sizeof *transforms);
    assert(records && owners && packets && ot && textures && camera && object && transforms);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)records > UINT32_MAX && (uintptr_t)ot > UINT32_MAX);
#endif
    camera->object = object; object->rotation = (MATRIX *)transforms;
    gte = &native_gte; ResetGraph(0);
    scene.records = records; scene.textures = texture_table;
    for (unsigned i = 0; i < 4; ++i) {
        memset(&textures[i], 0, sizeof textures[i]);
        textures[i].header.component_0_or_depth = 2; textures[i].header.component_1_or_tpage = 0x104;
        textures[i].pixel_x = 256; textures[i].pixel_y = 0;
        textures[i].u_top_left[0] = 0; textures[i].v_top_left[0] = 0;
        textures[i].u_top_right[0] = 31; textures[i].v_top_right[0] = 0;
        textures[i].u_bottom_left[0] = 0; textures[i].v_bottom_left[0] = 31;
        textures[i].u_bottom_right[0] = 31; textures[i].v_bottom_right[0] = 31;
        texture_table[i] = &textures[i];
    }
}
static void setup_gpu(unsigned output)
{
    gpu_set_colour((ColourMode)output); gpu_gp1(0); gpu_gp1(0x03000000);
    gpu_gp1(0x08000009); gpu_gp1(0x0703c000);
    gpu_gp0(0x02000000); gpu_gp0(0); gpu_gp0(0x02000400);
    gpu_gp0(0xe1000200); gpu_gp0(0xe2000000); gpu_gp0(0xe3000000);
    gpu_gp0(0xe407ffff); gpu_gp0(0xe5000000); gpu_gp0(0xe6000000);
    gpu_gp0(0xa0000000); gpu_gp0(256); gpu_gp0(0x00200020);
    for (unsigned i = 0; i < 512; ++i) gpu_gp0(0x03e0001f ^ ((i & 8) ? 0x7fff7fff : 0));
}
static void snapshot(FILE *out, unsigned emitted, s16 remaining)
{
    assert(fwrite(&emitted, 4, 1, out) == 1 && fwrite(&remaining, 2, 1, out) == 1);
    for (unsigned i = 0; i < RECORDS; ++i) assert(fwrite(&records[i], 24, 1, out) == 1);
    u32 registers[64];
    for (unsigned i = 0; i < 32; ++i) {
        registers[i] = gte_read_data(gte, i); registers[i + 32] = gte_read_ctrl(gte, i);
    }
    /* RGB-only snapshot: retail leaves the local color CODE byte unwritten.
     * These four pass-through CODE bytes are not checked; this fixture does
     * not establish full GTE data-register parity or safe future CODE use. */
    registers[6] &= 0xffffff; registers[20] &= 0xffffff;
    registers[21] &= 0xffffff; registers[22] &= 0xffffff;
    assert(fwrite(registers, sizeof registers, 1, out) == 1);
    for (unsigned i = 0; i < emitted; ++i) {
        const void *payload = (const OT_TYPE *)&packets[i] + 1;
        assert(fwrite(payload, 4, 9, out) == 9);
    }
    u32 topology[OT_COUNT];
    for (unsigned i = 0; i < OT_COUNT; ++i) {
        uintptr_t next = ot[i].tag;
        topology[i] = next >= (uintptr_t)packets && next < (uintptr_t)(packets + emitted) ?
            0x10000u + (u32)(((POLY_FT4 *)next) - packets) : i;
        assert(ot[i].len == 0);
    }
    assert(fwrite(topology, sizeof topology, 1, out) == 1);
    gp0_count = 0; capture = out;
    DrawOTag(&ot[OT_COUNT - 1]); DrawSync(0);
    capture = NULL; assert(gp0_count == emitted * 9);
    gpu_copy_vram(vram); gpu_scanout(); gpu_copy_display(rgb, 320 * 3);
    uint64_t hashes[2] = {1469598103934665603ull,1469598103934665603ull};
    for (unsigned i = 0; i < sizeof vram; ++i) hashes[0] = (hashes[0] ^ ((u8 *)vram)[i]) * 1099511628211ull;
    for (unsigned i = 0; i < sizeof rgb; ++i) hashes[1] = (hashes[1] ^ rgb[i]) * 1099511628211ull;
    assert(fwrite(hashes, sizeof hashes, 1, out) == 1);
}
int main(int argc, char **argv)
{
    assert(argc == 2); FILE *out = fopen(argv[1], "wb"); assert(out); initialize();
    const s16 counts[] = {0,1,4,24,48,49,60}; unsigned cases = 0;
    for (unsigned output = 0; output < 3; ++output)
        for (unsigned geometry = 0; geometry < 5; ++geometry)
            for (unsigned held = 0; held < 2; ++held)
                for (unsigned n = 0; n < sizeof counts / sizeof *counts; ++n) {
                    s16 count = counts[n], loaded = count / 2;
                    setup_gpu(output); gte_reset(gte);
                    gte->ofx = 160 * 65536 + 13; gte->ofy = 120 * 65536 - 29; gte->h = 160;
                    memset(records, 0, RECORDS * sizeof *records); memset(packets, 0xa5, 49 * sizeof *packets);
                    memset(transforms, 0, 3 * sizeof *transforms);
                    for (unsigned i = 0; i < 3; ++i) {
                        MATRIX *m = (MATRIX *)&transforms[i]; m->m[0][0] = m->m[1][1] = m->m[2][2] = 4096;
                    }
                    object->x = 0; object->y = 0; object->z = 0; camera->rot[2] = geometry == 3 ? -32768 : 123;
                    transforms[0].parent = &transforms[1];
                    scene.loaded = loaded; scene.count = count;
                    scene.loaded_texture_base = 0; scene.inserted_texture_base = 2;
                    scene.stamp = 1234; scene.aspect = 192 + geometry * 32;
                    scene.screen = 160; scene.distance = 2000;
                    for (unsigned i = 0; i < OT_COUNT; ++i) {
                        ot[i].len = 0; if (i) ot[i].tag = (uintptr_t)&ot[i-1]; else termPrim(&ot[i]);
                    }
                    for (s32 i = 0; i < count; ++i) {
                        ship_track_object_set_stamp(&owners[i], geometry == 1 && (i & 1) ? 999 : 1234);
                        records[i].pos[0] = geometry == 4 ? 0 : (i % 8) * 120 - 420;
                        records[i].pos[1] = geometry == 4 ? 0 : (i / 8) * 120 - 300;
                        records[i].pos[2] = geometry == 2 ? -5000 : geometry == 3 ? 65536 : 300;
                        records[i].unk0c = 256; records[i].unk0e = 192;
                        records[i].flags = 0x8003 | ((i & 63) << 4); records[i].unk12 = i * 17;
                        records[i].unk14 = i & 1;
                        records[i].unk15 = i % 3 ? 240 : 31; records[i].unk16 = 130; records[i].unk17 = 70;
                        records[i].owner = &owners[i];
                    }
                    unsigned emitted; s16 remaining;
                    ShipRenderer renderer = {.gte=gte, .ot=ot, .packets=(u8 *)packets, .width=320, .height=240};
                    ship_billboards_sample(&scene, 0);
                    ship_billboards_submit(&renderer, &scene, camera);
                    if (!held) ship_billboards_advance(gte, &scene);
                    emitted = (renderer.packets - (u8 *)packets) / sizeof *packets; remaining = scene.count;
                    assert(emitted <= 48 && remaining == (count && !held ? loaded : count));
                    snapshot(out, emitted, remaining); ++cases;
                }
    assert(fclose(out) == 0);
    free(records); free(owners); free(packets); free(ot); free(textures); free(camera); free(object); free(transforms);
    printf("billboards: pointers=%zu; %u caller/continuation cases, 48/49 overflow, owner visibility, GTE, payloads, OT, GP0 and VRAM/RGB hashes\n", sizeof(void *), cases);
    return 0;
}
