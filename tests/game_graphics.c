/* Compare the native and sanitized builds' fixed-width scene data, GP0
 * streams, VRAM and RGB scanout.
 * The GP0 wrapper records commands and still invokes the actual rasterizer. */
#include "graphics.h"
#include "wipe/gpu.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *commands;
static unsigned command_count;
static uint16_t vram[VRAM_W * VRAM_H];
static uint8_t display[320 * 240 * 3];

void __real_gpu_gp0_list(const uint32_t *words, int count);
void __wrap_gpu_gp0_list(const uint32_t *words, int count)
{
    if (commands) {
        assert(fwrite(words, sizeof *words, count, commands) == (size_t)count);
        command_count += count;
    }
    __real_gpu_gp0_list(words, count);
}

static void check_link(const void *packet, const void *next, unsigned words)
{
    const OT_TYPE *tag = packet;
    assert(tag->tag == (uintptr_t)next);
    assert(tag->len == words);
}


static void prepare_gpu(ColourMode colour)
{
    gpu_set_colour(colour);
    gpu_gp1(0);
    gpu_gp1(0x03000000);
    gpu_gp1(0x05000000);
    gpu_gp1(0x08000009); /* PAL, 320 pixels, 15-bit scanout. */
    gpu_gp1(0x0703c000); /* 240 display lines. */
    gpu_gp0(0x02000000);
    gpu_gp0(0);
    gpu_gp0((512u << 16) | 1024u);
    gpu_gp0(0xe1000200); /* Dither enabled, fixed by the environment. */
    gpu_gp0(0xe2000000);
    gpu_gp0(0xe3000000);
    gpu_gp0(0xe407ffff);
    gpu_gp0(0xe5000000);
    gpu_gp0(0xe6000000);
    /* A real 15-bit texture upload. Texture storage does not overlap drawing. */
    gpu_gp0(0xa0000000);
    gpu_gp0(256);
    gpu_gp0((256u << 16) | 128u);
    for (unsigned y = 0; y < 256; ++y) {
        for (unsigned x = 0; x < 128; x += 2) {
            uint16_t a = ((x ^ y) & 8) ? 0x001f : 0x7c00;
            uint16_t b = (((x + 1) ^ y) & 8) ? 0x03e0 : 0x7fff;
            gpu_gp0(a | ((uint32_t)b << 16));
        }
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb");
    assert(out);
    u16 *texture = malloc(3 * sizeof *texture);
    assert(texture);
    texture[0] = 0;
    texture[1] = 0x104; /* 15-bit texture page at (256,0). */
    texture[2] = 0x1234;
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)texture > UINT32_MAX);
#endif
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)scene_grid_primitives > UINT32_MAX);
#endif
    ResetGraph(0);
    for (unsigned scenario = 0; scenario < 9; ++scenario) {
        GridPrimitiveSet *record = &scene_grid_primitives[scenario % 3];
        u8 colours[64 * 8 * 3];
        for (unsigned i = 0; i < sizeof colours; ++i)
            colours[i] = (u8)(i * 17 + 3);
        colours[0] = 8;
        colours[1] = 255;
        colours[2] = 16;
        memset(record, 0, sizeof *record);
        memset(&race_speed_class, 0, sizeof race_speed_class);
        race_speed_class.sky_center_y = 123;
        race_speed_class.sky_edge_drop = 57;
        race_speed_class.sky_row_spacing = 85;
        race_speed_class.grid_azimuth_offset = -31;
        race_speed_class.grid_primitive_variant = (u8)(scenario % 3);
        ship_backdrop_setup(colours, 1);
        ship_grid_primitives_init(record, texture);
        assert(scene_grid_azimuth_offset == -31);
        assert(scene_clear_red == 8 && scene_clear_green == 252 && scene_clear_blue == 20);
        assert(scene_sky_vertices[0][0].vy == -5472);
        assert(scene_sky_vertices[0][7].vy == 123);
        assert(scene_sky_vertices[0][9].vy == 66);
        assert(record->strip_first == record->strip);
        assert(record->strip_last == &record->strip[63]);
        assert(fwrite(colours, sizeof colours, 1, out) == 1);
        assert(fwrite(scene_sky_colors, sizeof scene_sky_colors, 1, out) == 1);
        assert(fwrite(scene_sky_vertices, sizeof scene_sky_vertices, 1, out) == 1);
        for (unsigned row = 0; row < 25; ++row) {
            for (unsigned col = 0; col < 7; ++col) {
                POLY_G4 *p = &record->grid[row][col];
                const void *next = col < 6 ? (void *)&record->grid[row][col + 1]
                    : row < 24 ? (void *)&record->grid[row + 1][0] : (void *)record->strip;
                check_link(p, next, 8);
                p->r0 = 8; p->g0 = 252; p->b0 = 20;
                p->r1 = (u8)(row * 9); p->g1 = 32; p->b1 = (u8)(col * 37);
                p->r2 = 220; p->g2 = (u8)(row * 8); p->b2 = 96;
                p->r3 = (u8)(col * 32); p->g3 = 80; p->b3 = 240;
                p->x0 = p->x2 = 32 + col * 8;
                p->x1 = p->x3 = p->x0 + 8;
                p->y0 = p->y1 = 16 + row * 4;
                p->y2 = p->y3 = p->y0 + 4;
            }
        }
        for (unsigned i = 0; i < 64; ++i) {
            POLY_FT4 *p = &record->strip[i];
            check_link(p, &record->strip[i + 1], 9);
            assert(p->tpage == texture[1] && p->clut == texture[2]);
            p->x0 = p->x2 = 16 + (i % 16) * 12;
            p->x1 = p->x3 = p->x0 + 12;
            p->y0 = p->y1 = 144 + (i / 16) * 12;
            p->y2 = p->y3 = p->y0 + 12;
        }
        TILE back = {0}, front = {0};
        DR_STP mask = {0};
        setTile(&back);
        setTile(&front);
        back.r0 = 255;
        front.g0 = 255;
        back.x0 = front.x0 = 34;
        back.y0 = front.y0 = 18;
        back.w = back.h = 16;
        front.w = front.h = 3;
        setDrawStp(&mask, 1);
        prepare_gpu((ColourMode)(scenario / 3));
        command_count = 0;
        commands = out;
        OT_TYPE ot[4];
#if UINTPTR_MAX > UINT32_MAX
        assert((uintptr_t)ot > UINT32_MAX);
#endif
        assert(ClearOTagR(ot, 4) == ot);
        check_link(&ot[3], &ot[2], 0);
        check_link(&ot[2], &ot[1], 0);
        check_link(&ot[1], &ot[0], 0);
        addPrim(&ot[3], &back);
        addPrim(&ot[2], &mask);
        addPrim(&ot[0], &front);
        /* The builder deliberately leaves its strip tail unfinished. Link
         * that tail to the table here, as the real scene renderer must do. */
        addPrims(&ot[1], &record->grid[0][0], &record->strip[63]);
        DrawOTag(&ot[3]);
        DrawSync(0);
        commands = NULL;
        assert(command_count == 1992);
        gpu_copy_vram(vram);
        assert(vram[18 * VRAM_W + 34] == 0x83e0);
        assert(fwrite(vram, sizeof vram, 1, out) == 1);
        gpu_scanout();
        gpu_copy_display(display, 320 * 3);
        assert(fwrite(display, sizeof display, 1, out) == 1);
    }
    printf("graphics: pointers=%zu record=%zu texture=%p records=%p; "
           "9 scenarios, 1992 GP0 words each, scene data/VRAM/RGB captured\n",
           sizeof(void *), sizeof(GridPrimitiveSet), (void *)texture, (void *)scene_grid_primitives);
    free(texture);
    assert(fclose(out) == 0);
    return 0;
}
