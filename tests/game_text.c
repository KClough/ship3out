#include "text.h"

#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { ShipOrderingTag tag; uint32_t command; } Head;
typedef struct { bool extended; int32_t font, mode; } TextCase;

static void header(ShipOrderingTag *tag, uintptr_t next, unsigned length)
{
    tag->tag = next;
    tag->len = length;
}

static void check_link(const ShipOrderingTag *tag, uintptr_t next, unsigned length)
{
    assert(tag->tag == next && tag->len == length);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *output = fopen(argv[1], "wb");
    assert(output);
    Glyph (*font_storage)[64] = malloc(6 * sizeof *font_storage);
    QuadTextureResource *textures = malloc(32 * sizeof *textures);
    const QuadTextureResource *table[32];
    for (unsigned i = 0; i < 32; ++i) table[i] = &textures[i];
    Head *heads = malloc(2 * sizeof *heads);
    ShipOrderingTag *tail = malloc(sizeof *tail);
    POLY_FT4 *polys = malloc(2 * sizeof *polys);
    assert(font_storage && textures && heads && tail && polys);
    Glyph *fonts[6] = {font_storage[0], font_storage[1], font_storage[2], font_storage[3], font_storage[4], font_storage[5]};
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)font_storage > UINT32_MAX && (uintptr_t)textures > UINT32_MAX);
#endif
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)heads > UINT32_MAX && (uintptr_t)polys > UINT32_MAX);
#endif
    for (unsigned font = 0; font < 6; ++font)
        for (unsigned code = 0; code < 64; ++code)
            fonts[font][code] = (Glyph){
                .u = (int16_t)(code * 17 - 100 + font * 31),
                .v = (int16_t)(code * 13 + font * 83),
                .width = (int16_t)((code * 7 + font * 3) % 263 - 2)
            };
    memset(textures, 0, 32 * sizeof *textures);
    for (unsigned i = 0; i < 32; ++i) {
        textures[i].header.component_2_or_clut = (int16_t)(0x8000 + i * 129);
        textures[i].palette_x = i * 33;
        textures[i].palette_y = i * 67;
        textures[i].pixel_x = (int16_t)(i * 71 - 100);
        textures[i].pixel_y = (int16_t)(i * 131 - 200);
    }
    TextCase cases[100];
    unsigned case_count = 0;
    for (int mode = -2; mode < 20; ++mode) cases[case_count++] = (TextCase){false, 0, mode};
    for (int mode = 0; mode < 5; ++mode) cases[case_count++] = (TextCase){true, 18, mode};
    for (int mode = 0; mode < 10; ++mode) cases[case_count++] = (TextCase){true, 8, mode};
    for (int mode = 6; mode < 10; ++mode) cases[case_count++] = (TextCase){true, 9, mode};
    for (int mode = -2; mode < 20; ++mode) cases[case_count++] = (TextCase){true, 16, mode};
    const int special_modes[] = {0x200, 0x201, 0x300, 0x301, 0x302, 0x900, 0x901};
    for (unsigned i = 0; i < 7; ++i) {
        cases[case_count++] = (TextCase){true, 16, special_modes[i]};
        if (i < 2 || i >= 5) cases[case_count++] = (TextCase){true, 8, special_modes[i]};
    }
    cases[case_count++] = (TextCase){true, 16, INT32_MIN};
    cases[case_count++] = (TextCase){true, 16, INT32_MAX};
    const int unsupported_font_ids[] = {INT32_MIN, 7, 10, INT32_MAX};
    for (unsigned i = 0; i < 4; ++i) cases[case_count++] = (TextCase){true, unsupported_font_ids[i], 0};
    assert(case_count <= sizeof cases / sizeof cases[0]);
    const int32_t positions[][2] = {{0, 0}, {-32769, 32767}, {INT32_MAX, INT32_MIN}, {256, -256}};
    const int32_t tint[] = {-1, 51, 256};
    unsigned scenarios[2] = {0, 0};
    for (unsigned which = 0; which < case_count; ++which) {
        TextCase test = cases[which];
        bool draws = !test.extended || test.font == 8 || test.font == 9 || test.font == 16 || test.font == 18;
        unsigned codes = draws ? 64 : 1, positions_count = draws ? 4 : 1;
        unsigned styles = test.extended && draws ? 2 : 1;
        unsigned tints = test.extended && (test.mode == 0x201 || test.mode == 0x302) ? 3 : 1;
        for (int32_t code = 0; code < (int32_t)codes; ++code)
            for (unsigned position = 0; position < positions_count; ++position)
                for (unsigned buffer = 0; buffer < 2; ++buffer)
                    for (unsigned style = 0; style < styles; ++style)
                        for (unsigned color = 0; color < tints; ++color) {
                            memset(polys, 0xa5, 2 * sizeof *polys);
                            for (unsigned i = 0; i < 2; ++i) {
                                header((ShipOrderingTag *)&polys[i], 0xffffffu, 9);
                                polys[i].code = 0x2c | style;
                                polys[i].r0 = 0x90 + style + i;
                                polys[i].g0 = 0x40 + style + i;
                                polys[i].b0 = 0x10 + style + i;
                            }
                            uint8_t before[2][36];
                            for (unsigned i = 0; i < 2; ++i) memcpy(before[i], &polys[i].r0, 36);
                            header(tail, 0xffffffu, 0);
                            uintptr_t first = (uintptr_t)&polys[0], last = (uintptr_t)&polys[1], successor = (uintptr_t)tail;
                            ShipTextRenderer ctx = {
                                .fonts = {fonts[0], fonts[1], fonts[2], fonts[3]},
                                .textures = table, .texture_base = 4, .next = polys, .head = &heads[buffer].tag
                            };
                            ShipExtendedTextRenderer extended = {
                                .base = ctx, .font8_side = fonts[4], .font8_special = fonts[5],
                                .font18_textures = {0, 1, 2, 3}, .font8_textures = {5, 6, 7, 8, 9, 10},
                                .side8_textures = {11, 12}, .side9_textures = {13, 14}, .font16_textures = {15, 16, 17, 18}
                            };
                            for (unsigned i = 0; i < 2; ++i) {
                                header(&heads[i].tag, successor, 1);
                                heads[i].command = 0;
                            }
                            int32_t x = positions[position][0], y = positions[position][1];
                            int32_t shade = tints == 3 ? tint[color] : 128;
                            uint32_t result[2];
                            for (unsigned call = 0; call < 2; ++call) {
                                int32_t glyph = (code + call) % 64;
                                if (test.extended) {
                                    result[call] = (uint32_t)ship_text_extended(&extended, glyph, x, y, test.font, shade, test.mode);
                                    assert(extended.base.next == polys + (draws ? call + 1 : 0));
                                } else {
                                    result[call] = (uint32_t)ship_text_glyph(&ctx, glyph, x, y, test.mode);
                                    assert(ctx.next == polys + call + 1);
                                }
                                if (!draws) assert(result[call] == (test.font < 10 ? 6u : 18u));
                                x = (int32_t)result[call];
                            }
                            check_link(&heads[buffer].tag, draws ? last : successor, 1);
                            check_link(&heads[buffer ^ 1].tag, successor, 1);
                            if (draws) {
                                check_link((ShipOrderingTag *)&polys[1], first, 9);
                                check_link((ShipOrderingTag *)&polys[0], successor, 9);
                            } else {
                                for (unsigned i = 0; i < 2; ++i) {
                                    check_link((ShipOrderingTag *)&polys[i], 0xffffffu, 9);
                                    assert(memcmp(before[i], &polys[i].r0, 36) == 0);
                                }
                            }
                            check_link(tail, 0xffffffu, 0);
                            assert(heads[0].command == 0 && heads[1].command == 0);
                            assert(fwrite(result, sizeof result, 1, output) == 1);
                            for (unsigned i = 0; i < 2; ++i) assert(fwrite(&polys[i].r0, 36, 1, output) == 1);
                            ++scenarios[test.extended];
                        }
    }
    assert(fclose(output) == 0);
    printf("text renderers: pointers=%zu; glyph=%u extended=%u scenarios; exact payload/advance, UVs, colour retention, boundaries, no-draw returns and list ordering checked\n", sizeof(void *), scenarios[0], scenarios[1]);
    free(font_storage); free(textures); free(heads); free(tail); free(polys);
    return 0;
}
