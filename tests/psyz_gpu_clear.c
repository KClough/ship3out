/* ClearImage must preserve the retail alignment, clipping and environment
 * transitions, not merely produce a black rectangle on a typical frame. */
#include "wipe/gpu.h"
#include <psyz.h>
#include <libgpu.h>
#include "libgpu_private.h"
typedef RECT ClearRect;
extern void GPU_cw(u_long *);
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t vram[VRAM_W * VRAM_H];

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *output = fopen(argv[1], "wb");
    assert(output);
    GpuVtable sdk;
    GPU_cw((u_long *)&sdk);
    const ClearRect rectangles[] = {
        {64, 12, 64, 16}, {65, 12, 64, 16}, {64, 12, 63, 16},
        {-2, -1, 65, 17}, {64, 12, -1, 16}, {0, 0, 1024, 512},
    };
    unsigned cases = 0;
    for (unsigned r = 0; r < sizeof rectangles / sizeof rectangles[0]; ++r)
        for (unsigned mode = 0; mode < 4; ++mode) {
            gpu_set_colour(mode & 1 ? COLOUR_DITHER : COLOUR_TRUNCATE);
            gpu_gp1(0);
            const uint32_t setup[] = {
                0x02204060, 0, 0x02000400,
                0xe1000200, 0xe2000000, 0xe3002814, 0xe403712c,
                0xe5004ff9, 0xe6000003,
            };
            for (unsigned i = 0; i < sizeof setup / sizeof setup[0]; ++i)
                gpu_gp0(setup[i]);
            ClearRect rect = rectangles[r];
            uint32_t color = 0x00579bcdu | ((mode & 2) << 30);
            uint32_t returned;
            returned = sdk.clr(&rect, color);
            assert(sdk.sync(0) == 0);
            assert(returned == 0);
            uint32_t state[4] = {gpu_status_bits()};
            for (unsigned i = 0; i < 3; ++i) {
                gpu_gp1(0x10000003 + i);
                state[i + 1] = gpu_read();
            }
            gpu_copy_vram(vram);
            assert(fwrite(&rect, sizeof rect, 1, output) == 1);
            assert(fwrite(state, sizeof state, 1, output) == 1);
            assert(fwrite(vram, sizeof vram, 1, output) == 1);
            ++cases;
        }
    assert(fclose(output) == 0);
    printf("GPU clear: pointers=%zu; %u aligned/unaligned/negative/clamped/dither/DFE scenarios, complete VRAM and environment\n",
           sizeof(void *), cases);
    return 0;
}
