/* Exercise the actual PSY-Z native GPU callbacks and raw command API.
 * The reference sends the equivalent words directly to the unchanged GPU. */
#include <psyz.h>
#include <libgpu.h>
#include "wipe/gpu.h"
#include "libgpu_private.h"
#include "asset.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void GPU_cw(u_long *);
static GpuVtable sdk;
static uint16_t expected[VRAM_W * VRAM_H], actual[VRAM_W * VRAM_H];
static uint8_t expected_rgb[320 * 240 * 3], actual_rgb[320 * 240 * 3];

static void start(int native)
{
    const uint32_t controls[] = {0, 0x03000000, 0x05000000, 0x08000009, 0x0703c000};
    const uint32_t words[] = {0x02000000, 0, 0x02000400, 0xe1000200,
        0xe2000000, 0xe3000000, 0xe407ffff, 0xe5000000, 0xe6000000};
    for (unsigned i = 0; i < sizeof controls / sizeof controls[0]; ++i) {
        if (native) Psyz_GpuDisplayCommand(controls[i]); else gpu_gp1(controls[i]);
    }
    for (unsigned i = 0; i < sizeof words / sizeof words[0]; ++i) {
        if (native) Psyz_GpuWriteGP0(words[i]); else gpu_gp0(words[i]);
    }
    if (native) assert(Psyz_GpuExeque() == 0);
}

/* A legal band scheduler that exposes feedback bugs deterministically. */
static void bottom_first(GpuRows *rows, const void *job, int y, int end)
{
    int mid = (y + end) / 2;
    rows(job, mid, end);
    rows(job, y, mid);
}

static void upload_pairs(unsigned xy, unsigned width, unsigned height, uint32_t pair)
{
    gpu_gp0(0xa0000000);
    gpu_gp0(xy);
    gpu_gp0((height << 16) | width);
    for (unsigned i = 0; i < width * height / 2; ++i) gpu_gp0(pair);
}

static void wrapped_feedback(void)
{
    start(0);
    gpu_parallel_rows = bottom_first;
    /* A direct texture at x=960 wraps u=64 onto x=0. Each destination
     * row must copy the previous row, including across the band boundary. */
    upload_pairs(0, 192, 1, 0x001f001f);
    upload_pairs(1u << 16, 192, 192, 0);
    gpu_gp0(0xe100010f); gpu_gp0(0x65000000); gpu_gp0(1u << 16);
    gpu_gp0(64); gpu_gp0((192u << 16) | 192);
    gpu_copy_vram(actual);
    assert(actual[192 * VRAM_W] == 0x001f);

    /* An 8-bit CLUT at x=1008 wraps entries 17 and 18 to x=1,2.
     * Row 64 replaces entry 17 with entry 18. Later rows must see it. */
    upload_pairs((256u << 16) | 512, 96, 192, 0x12111211);
    upload_pairs((64u << 16) | 1, 2, 1, 0x03e0001f);
    gpu_gp0(0xe1000098); gpu_gp0(0x65000000); gpu_gp0(0);
    gpu_gp0(((64u << 6) | 63) << 16); gpu_gp0((192u << 16) | 192);
    gpu_copy_vram(actual);
    assert(actual[191 * VRAM_W] == 0x03e0);
    gpu_parallel_rows = NULL;
}

static void ordered_batch(void)
{
    /* Writes to the upper band feed a texture read in the lower band.
     * Later commands replace that source, blend, change mask state and
     * copy the result. Run the same stream immediately and bottom-first. */
    const uint32_t stream[] = {
        0xe403bd3f, 0x600000ff, 0, 0x00600140,
        0xe1000100, 0x65000000, 0x00800000, 0, 0x00600100,
        0x6000ff00, 0, 0x00600140,
        0xe6000001, 0x32808080, 0, 0x3478af, 319, 0xdc9911, 0x00ef00a0,
        0xe6000002, 0x620f9731, 0, 0x00f00140,
        0xe6000000, 0x80000000, 0x00800000, 0x01000200, 0x00400100,
        0xc0000000, 0x01000200, 0x00010002,
    };
    for (int mode = COLOUR_TRUNCATE; mode <= COLOUR_TRUE; ++mode) {
        uint32_t reads[2];
        for (int batch = 0; batch < 2; ++batch) {
            gpu_set_colour((ColourMode)mode);
            start(0);
            /* Clear all physical rows, including the true-colour shadow. */
            gpu_gp0(0x02000000); gpu_gp0(0); gpu_gp0(0x01ff03ff);
            gpu_gp0(0x02000000); gpu_gp0(0x01ff0000); gpu_gp0(0x000103ff);
            gpu_parallel_rows = batch ? bottom_first : NULL;
            if (batch) gpu_gp0_list(stream, sizeof stream / sizeof *stream);
            else for (unsigned i = 0; i < sizeof stream / sizeof *stream; ++i)
                gpu_gp0(stream[i]);
            reads[batch] = gpu_read();
            gpu_copy_vram(batch ? actual : expected);
            gpu_scanout();
            gpu_copy_display(batch ? actual_rgb : expected_rgb, 320 * 3);
        }
        assert(reads[0] == reads[1] && reads[0] != 0);
        assert(!memcmp(actual, expected, sizeof actual));
        assert(!memcmp(actual_rgb, expected_rgb, sizeof actual_rgb));
    }
    gpu_parallel_rows = NULL;
}

int main(void)
{
    wrapped_feedback();
    ordered_batch();
    GPU_cw((u_long *)&sdk);
    /* One packet deliberately contains both environment and geometry words.
     * No opcode-dependent host-width interpretation is permitted. */
    struct {
        OT_TYPE header;
        uint32_t words[8];
    } packet = {.words = {0xe5000000, 0x200000ff, 0x000a000a, 0x000a00c8,
                         0x00a00064, 0x6000ff00, 0x00140014, 0x00200030}};
    setlen(&packet, 8);
    termPrim(&packet);
    OT_TYPE ot[2];
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)&packet > UINT32_MAX && (uintptr_t)ot > UINT32_MAX);
#endif
    uint32_t image[24], expected_readback[24], status[2];
    uint8_t uploaded[100], readback[100];
    for (unsigned i = 0; i < 24; ++i) image[i] = 0x03e0001fu ^ (i * 0x1020103u);
    /* Odd rows/totals and 15/16/18/20-word CPU-to-DMA boundaries. */
    const int16_t dimensions[6][2] = {{5, 1}, {5, 2}, {5, 6}, {5, 7}, {8, 4}, {8, 5}};
    RECT rect = {256, 64, 0, 0};
    for (unsigned scenario = 0; scenario < 24; ++scenario) {
        rect.w = dimensions[(scenario / 2) % 6][0];
        rect.h = dimensions[(scenario / 2) % 6][1];
        unsigned transfer_words = (rect.w * rect.h + 1) / 2;
        unsigned offset = scenario / 12;
        for (unsigned i = 0; i < 24; ++i) ship_asset_put32(uploaded + offset + i * 4, image[i]);
        memset(readback, 0xa5, sizeof readback);
        memset(expected_readback, 0xa5, sizeof expected_readback);
        ColourMode colour = scenario & 1 ? COLOUR_DITHER : COLOUR_TRUNCATE;
        gpu_set_colour(colour);
        packet.words[0] = 0xe5000000u | ((scenario & 3) << 11) | (scenario & 3);
        for (int native = 0; native < 2; ++native) {
            gpu_parallel_rows = native ? bottom_first : NULL;
            start(native);
            if (native) {
                assert(sdk.otc(ot, 2) == 0);
                addPrim(&ot[1], &packet);
                sdk.cwc((u_long *)&ot[1]);
                assert(sdk.dws(&rect, uploaded + offset) == 0);
                assert(sdk.drs(&rect, readback + offset) == 0);
                assert(sdk.sync(0) == 0);
                assert(sdk.getctl(8) == 9);
                assert((uint32_t)sdk.param(5) == (packet.words[0] & 0x003fffff));
            } else {
                gpu_gp1(0x04000002);
                for (unsigned i = 0; i < 8; ++i) gpu_gp0(packet.words[i]);
                uint32_t size = ((uint32_t)rect.h << 16) | rect.w;
                gpu_gp1(0x04000000); gpu_gp0(0x01000000);
                gpu_gp0(0xa0000000); gpu_gp0(0x00400100); gpu_gp0(size);
                for (unsigned i = 0; i < transfer_words; ++i) {
                    if (transfer_words >= 16 && i == transfer_words % 16) gpu_gp1(0x04000002);
                    gpu_gp0(image[i]);
                }
                gpu_gp1(0x04000000); gpu_gp0(0x01000000);
                gpu_gp0(0xc0000000); gpu_gp0(0x00400100); gpu_gp0(size);
                for (unsigned i = 0; i < transfer_words; ++i) {
                    if (transfer_words >= 16 && i == transfer_words % 16) gpu_gp1(0x04000003);
                    expected_readback[i] = gpu_read();
                }
            }
            /* More than the SDK queue capacity; image data crosses a flush.
             * A lost GP0 word would corrupt this upload and subsequent draws. */
            const uint32_t upload[] = {0xa0000000, 0x01000200, 0x00800140};
            for (unsigned i = 0; i < 3; ++i) {
                if (native) Psyz_GpuWriteGP0(upload[i]); else gpu_gp0(upload[i]);
            }
            for (unsigned i = 0; i < 20480; ++i) {
                uint32_t word = (i * 1337u) ^ (0x7fff001fu + scenario);
                if (native) Psyz_GpuWriteGP0(word); else gpu_gp0(word);
            }
            if (native) assert(Psyz_GpuExeque() == 0);
            status[native] = gpu_status_bits();
            gpu_copy_vram(native ? actual : expected);
            gpu_scanout();
            gpu_copy_display(native ? actual_rgb : expected_rgb, 320 * 3);
        }
        assert(status[0] == status[1]);
        for (unsigned i = 0; i < 24; ++i)
            assert(ship_asset_u32(readback + offset + i * 4) == expected_readback[i]);
        for (unsigned i = 0; i < offset; ++i) assert(readback[i] == 0xa5);
        for (unsigned i = offset + 96; i < sizeof readback; ++i) assert(readback[i] == 0xa5);
        assert(!memcmp(actual, expected, sizeof actual));
        assert(!memcmp(actual_rgb, expected_rgb, sizeof actual_rgb));
    }
    puts("PSY-Z GPU: 24 aligned/unaligned OT/mixed-command/image/readback/queue-boundary scenarios, VRAM and RGB identical");
    return 0;
}
