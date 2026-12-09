/* Actual retail instructions versus the native64 resource path.
 * No loader/GPU mocks: compare consumed resources, packet payloads and VRAM. */
#define _POSIX_C_SOURCE 200809L
#include "resources.h"
#include "graphics.h"
#include "frame.h"
#include "wipe/gpu.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define LIVE(x) (x)

enum { TEMP_BYTES = 65536, MAIN_BYTES = 16384, PREFIX = 16384 };
static heap_blk *temp, *main_heap;
static u32 *toc;
static u8 *setup;
static FILE *capture;
static u16 vram[VRAM_W * VRAM_H];
static u8 temp_storage[TEMP_BYTES] __attribute__((aligned(16)));
static u8 main_storage[MAIN_BYTES] __attribute__((aligned(16)));
static u32 native_toc[6];
static u8 native_setup[6];
/* The reader borrows staged entries; native temp never holds an archive. */
static u8 native_stage[PREFIX] __attribute__((aligned(16)));
#define STAGE native_stage

typedef struct { u8 bytes[32768]; unsigned bits; } Packed;
static void bits(Packed *p, unsigned value, unsigned count)
{
    while (count--) {
        assert(p->bits < sizeof p->bytes * 8);
        p->bytes[p->bits / 8] |= ((value >> count) & 1) << (7 - p->bits % 8);
        ++p->bits;
    }
}
static size_t literals(Packed *p, const u8 *source, size_t bytes)
{
    memset(p, 0, sizeof *p);
    for (size_t i = 0; i < bytes; ++i) bits(p, 0x100 | source[i], 9);
    bits(p, 0, 14);
    return (p->bits + 7) / 8;
}
static void *host(const void *p) { return (void *)p; }
void __real_gpu_gp0(uint32_t);
void __wrap_gpu_gp0(uint32_t word)
{
    if (capture) assert(fwrite(&word, 4, 1, capture) == 1);
    __real_gpu_gp0(word);
}

static void initialize(void)
{
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)temp_storage > UINT32_MAX && (uintptr_t)scene_grid_primitives > UINT32_MAX);
#endif
    temp = (heap_blk *)temp_storage; main_heap = (heap_blk *)main_storage;
    toc = native_toc; setup = native_setup;
    ResetGraph(0);
    /* The guest branch's fixture registers the game's queue completion as the
     * draw callback; the native upload barrier waits on the same retirement. */
    static ShipFrame frame = {.head = 1};
    ship_frame_bind(&frame);
    DrawSyncCallback(ship_frame_complete);
}
static void arenas(void)
{
    memset(temp, 0, TEMP_BYTES); memset(main_heap, 0, MAIN_BYTES);
    ship_heap_init(temp, TEMP_BYTES, main_heap, MAIN_BYTES);
}
static void cursor_at(u32 next)
{
    ship_archive_view(native_stage, toc, 2, next);
}
static u32 cursor(void)
{
    return ship_archive.next;
}
static void unwind(void)
{
    ship_archive_next();
}
static void *fetch(unsigned mode)
{
    return ship_archive_entry(mode);
}
static void check_free(heap_blk *heap, unsigned size)
{
    assert(!heap->flag && !heap->next && heap->size == size - sizeof *heap);
    assert(heap->used == heap->size);
}
static void stream_cases(FILE *out)
{
    Packed packed = {0};
    u8 expected[10000], window[8192];
    unsigned length = 0, pos = 1;
    /* Initialize every ring cell, then exercise wrap, overlap and both match
     * length endpoints. No reference ever consumes an uninitialized byte. */
    for (unsigned i = 0; i < 8192; ++i) {
        u8 byte = i * 7 + 11;
        bits(&packed, 0x100 | byte, 9);
        expected[length++] = window[pos] = byte;
        pos = (pos + 1) & 8191;
    }
    for (unsigned match = 0; match < 32; ++match) {
        unsigned offset = match % 2 ? pos - 1 : 8190;
        if (!offset) offset = 8191;
        unsigned count = match % 3 ? 18 : 3;
        bits(&packed, offset, 14); bits(&packed, count - 3, 4);
        for (unsigned i = 0; i < count; ++i) {
            u8 byte = window[(offset + i) & 8191];
            expected[length++] = window[pos] = byte;
            pos = (pos + 1) & 8191;
        }
    }
    bits(&packed, 0, 14);
    for (unsigned compressed = 0; compressed < 2; ++compressed)
        for (unsigned mode = 0; mode < 2; ++mode)
            for (unsigned retain = 0; retain < 2; ++retain) {
                arenas();
                toc[0] = 0x200; toc[1] = length;
                toc[2] = compressed ? (packed.bits + 7) / 8 : length;
                memcpy(STAGE + toc[0], compressed ? packed.bytes : expected, toc[2]);
                cursor_at(0);
                u8 *payload = fetch(mode);
                assert(payload && memcmp(payload, expected, length) == 0);
                assert(fwrite(payload, length, 1, out) == 1);
                unwind();
                assert(cursor() == UINT32_MAX);
                if (mode) {
                    assert(memcmp(payload, expected, length) == 0);
                    ship_heap_free(temp, (uintptr_t)payload);
                }
                check_free(temp, TEMP_BYTES);
                assert(fetch(0) == NULL && fetch(1) == NULL);
            }
}
static void packet(FILE *out, const void *p, const void *next, unsigned words)
{
    const OT_TYPE *tag = p;
    assert(tag->tag == (uintptr_t)next && tag->len == words);
    const void *data = tag + 1;
    assert(fwrite(data, 4, words, out) == words);
}
static void unaligned_textures(void)
{
    for (unsigned type = 0; type < 2; ++type) {
        u8 storage[1060] = {0};
        u8 *bytes = storage + 1;
        unsigned rect = type ? 0x218 : 0x38;
        unsigned length = rect + 8 + 512;
        storage[0] = 0x6a; bytes[length] = 0xab;
        bytes[0] = 0x10; bytes[4] = 8 | type;
        if (type) {
            bytes[13] = 3; bytes[14] = 0xe0; bytes[15] = 1;
            bytes[17] = 1; bytes[18] = 1;
            bytes[rect] = 0x40; bytes[rect + 1] = 2; bytes[rect + 2] = 128;
        }
        bytes[rect + 4] = 8; bytes[rect + 6] = 32;
        bytes[20] = 0x1f; bytes[22] = 0xe0; bytes[23] = 3;
        for (unsigned i = 0; i < 512; ++i) bytes[rect + 8 + i] = i * 13 + 7;
        arenas();
        texture_palette_cursor_x = 960; texture_palette_cursor_y = 480;
        texture_pixels_cursor_x = 512; texture_pixels_cursor_y = 480;
        QuadTextureResource *texture = ship_texture_upload_indexed(bytes, 1);
        int x = type ? 576 : 512, y = type ? 128 : 480;
        int clut_x = type ? 768 : 960;
        assert(texture->header.component_0_or_depth == (s16)type);
        assert(texture->header.component_1_or_tpage == (type ? 169 : 56));
        assert(texture->header.component_2_or_clut == (480 * 64 + clut_x / 16));
        assert(texture->palette_x == clut_x && texture->palette_y == 480);
        assert(texture->palette_width == (type ? 256 : 16) && texture->palette_height == 1);
        assert(texture->pixel_x == x && texture->pixel_y == y);
        assert(texture->pixel_width == 8 && texture->pixel_height == 32);
        assert(texture->u_top_left[0] == 0 && texture->v_top_left[0] == (type ? 128 : 224));
        assert(texture->u_bottom_right[0] == (type ? 15 : 31));
        assert(texture->v_bottom_right[0] == (type ? 159 : 255));
        assert(storage[0] == 0x6a && bytes[length] == 0xab);
        if (!type) {
            static const u8 palette_rect[8] = {0xc0, 3, 0xe0, 1, 16, 0, 1, 0};
            static const u8 pixel_rect[8] = {0, 2, 0xe0, 1, 8, 0, 32, 0};
            assert(!memcmp(bytes + 12, palette_rect, 8));
            assert(!memcmp(bytes + rect, pixel_rect, 8));
            assert(texture_palette_cursor_x == 976 && texture_palette_cursor_y == 480);
            assert(texture_pixels_cursor_x == 520 && texture_pixels_cursor_y == 0);
        }
        gpu_copy_vram(vram);
        assert(vram[480 * VRAM_W + clut_x] == 0x001f);
        assert(vram[480 * VRAM_W + clut_x + 1] == 0x03e0);
        for (unsigned i = 0; i < 256; ++i) {
            u16 expected = ((i * 26 + 7) & 255) | (((i * 26 + 20) & 255) << 8);
            assert(vram[(y + i / 8) * VRAM_W + x + i % 8] == expected);
        }
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb"); assert(out);
    initialize(); stream_cases(out);
    const unsigned modes[] = {0, 1, 13, 14, 15};
    unsigned scenarios = 0;
    for (unsigned type = 0; type < 2; ++type)
        for (unsigned packing = 0; packing < 4; ++packing)
            for (unsigned placement = 0; placement < 3; ++placement)
                for (unsigned mode = 0; mode < 5; ++mode) {
                    arenas();
                    IndexedTexture *image = calloc(1, 4096); assert(image);
                    image->magic = 0x10; image->flags = 8 | type;
                    for (unsigned i = 0; i < (type ? 256u : 16u); ++i)
                        image->image.eight.colors[i] = (i * 1709 + 0x8421) & 0xffff;
                    u16 *rect = type ? image->image.eight.rect : image->image.four.rect;
                    rect[2] = 8; rect[3] = 32;
                    if (type || placement == 2) { rect[0] = 576; rect[1] = 128; }
                    image->palette_rect[2] = type ? 256 : 16; image->palette_rect[3] = 1;
                    if (type || placement == 2) { image->palette_rect[0] = 768; image->palette_rect[1] = 480; }
                    u8 *pixels = type ? image->image.eight.pixels : image->image.four.pixels;
                    for (unsigned i = 0; i < 512; ++i) pixels[i] = i * 13 + 7;
                    u8 colors[1536];
                    for (unsigned i = 0; i < sizeof colors; ++i) colors[i] = i * 17 + 3;
                    Packed packed;
                    toc[0] = 0x200; toc[1] = sizeof colors;
                    toc[2] = packing & 1 ? literals(&packed, colors, sizeof colors) : sizeof colors;
                    memcpy(STAGE + toc[0], packing & 1 ? packed.bytes : colors, toc[2]);
                    toc[3] = 0x1000; toc[4] = (size_t)(pixels - (u8 *)image) + 512;
                    toc[5] = packing & 2 ? literals(&packed, (u8 *)image, toc[4]) : toc[4];
                    memcpy(STAGE + toc[3], packing & 2 ? packed.bytes : (u8 *)image, toc[5]);
                    cursor_at(1);
                    free(image);
                    memset(setup, 0, 6); setup[5] = modes[mode];
                    LIVE(texture_palette_cursor_x) = placement == 1 ? 1008 : 960;
                    LIVE(texture_palette_cursor_y) = 480;
                    LIVE(texture_pixels_cursor_x) = placement == 1 ? 576 : 512;
                    LIVE(texture_pixels_cursor_y) = placement == 1 ? 224 : 480;
                    memset(&LIVE(race_speed_class), 0, sizeof(SpeedClass));
                    LIVE(race_speed_class).sky_center_y = 123;
                    LIVE(race_speed_class).sky_edge_drop = 57;
                    LIVE(race_speed_class).sky_row_spacing = 85;
                    LIVE(race_speed_class).grid_azimuth_offset = -31;
                    LIVE(race_speed_class).grid_primitive_variant = placement;
                    memset(LIVE(scene_grid_primitives), 0, sizeof LIVE(scene_grid_primitives));
                    gpu_gp1(0); gpu_gp0(0x02000000); gpu_gp0(0); gpu_gp0(0x02000400);
                    capture = out;
                    ship_scene_load_resources(setup);
                    capture = NULL;
                    check_free(temp, TEMP_BYTES);
                    assert(cursor() == UINT32_MAX);
                    assert(!main_heap->flag && main_heap->next);
                    heap_blk *allocated = host((void *)(uintptr_t)main_heap->next);
                    assert(allocated->flag == 1 && !allocated->next && allocated->size == 40);
                    assert(fwrite(host((void *)(uintptr_t)allocated->block), 38, 1, out) == 1);
                    u32 state[] = {LIVE(texture_palette_cursor_x), LIVE(texture_palette_cursor_y), LIVE(texture_pixels_cursor_x), LIVE(texture_pixels_cursor_y),
                        LIVE(scene_clear_red), LIVE(scene_clear_green), LIVE(scene_clear_blue), LIVE(scene_grid_azimuth_offset)};
                    assert(fwrite(state, sizeof state, 1, out) == 1);
                    assert(fwrite(LIVE(scene_sky_colors), sizeof LIVE(scene_sky_colors), 1, out) == 1);
                    assert(fwrite(LIVE(scene_sky_vertices), sizeof LIVE(scene_sky_vertices), 1, out) == 1);
                    for (unsigned r = 0; r < 3; ++r) {
                        GridPrimitiveSet *record = &LIVE(scene_grid_primitives)[r];
                        for (unsigned y = 0; y < 25; ++y)
                            for (unsigned x = 0; x < 7; ++x) {
                                const void *next = x < 6 ? (void *)&record->grid[y][x + 1]
                                    : y < 24 ? (void *)&record->grid[y + 1][0] : (void *)record->strip;
                                packet(out, &record->grid[y][x], next, 8);
                            }
                        for (unsigned i = 0; i < 64; ++i)
                            packet(out, &record->strip[i], &record->strip[i + 1], 9);
                    }
                    gpu_copy_vram(vram);
                    assert(fwrite(vram, sizeof vram, 1, out) == 1);
                    ++scenarios;
                }
    assert(fclose(out) == 0);
    unaligned_textures();
    printf("scene resources: pointers=%zu; %u full loader/upload/three-record scenarios; 8 borrow/copy/LZSS overlap/wrap/retain lifecycles\n", sizeof(void *), scenarios);
    return 0;
}
