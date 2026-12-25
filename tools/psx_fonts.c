/* Host-side part of disc.py. Reuse the native atlas builder;
 * the console needs neither a UTF-8 message table nor a glyph rasterizer. */
#include "font_cyrillic.h"
#include "../src/psx/include/psx_fonts.h"
#include <stdio.h>
#include <string.h>

#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error PSX font tables require a little-endian build host
#endif
_Static_assert(sizeof(Glyph) == 6, "PSX glyph layout");

static void emit(const void *data, size_t bytes)
{
    if (fwrite(data, 1, bytes, stdout) != bytes) abort();
}

int main(int argc, char **argv)
{
    static ShipFontLayouts source;
    static PsxFonts out;
    static u8 widths[6][200];
    if (fread(widths, 1, sizeof widths, stdin) != sizeof widths) abort();
    for (unsigned i = 0; i < 6; ++i) source.widths[i] = widths[i];
    ship_font_configure(&source, 8, 0);
    ship_font_configure(&source, 8, 2);
    ship_font_configure(&source, 18, 0);
    ship_font_configure(&source, 8, 1);
    ship_font_configure(&source, 9, 1);
    ship_font_configure(&source, 16, 0);

    u8 *images[27];
    ShipTextureBatch batch = {.images = images, .capacity = 27};
    static u8 bank[0x421d0 - 0x3c010];
    if (fread(bank, 1, sizeof bank, stdin) != sizeof bank) abort();
    ship_texture_unpack(&batch, bank);
    if (batch.count != 27) abort();
    ship_font_cyrillic(&source, &batch);

    memcpy(out.font18, source.font18, 64 * sizeof(Glyph));
    memcpy(out.font16, source.font16, 64 * sizeof(Glyph));
    memcpy(out.font8, source.font8, 64 * sizeof(Glyph));
    memcpy(out.side9, source.side9, 100 * sizeof(Glyph));
    memcpy(out.side8, source.side8, sizeof out.side8);
    memcpy(out.special8, source.special8, sizeof out.special8);
    /* Fold aliases back to the corresponding retail slots. Both cases
     * also map to a single display entry, even for non-Latin letters. */
    unsigned display = 64, side = 100;
    memset(out.display, 0xff, sizeof out.display);
    memset(out.side, 0xff, sizeof out.side);
    memset(out.compact, 0xff, sizeof out.compact);
    for (unsigned i = 0; i < 128; ++i) {
        int letter = ship_russian_letter(i + 128);
        if (letter < 0) continue;
        unsigned code = SHIP_RU_FIRST + letter % SHIP_RU_LETTERS;
        unsigned j = 0;
        while (j < display && memcmp(&out.font18[j], &source.font18[code], sizeof(Glyph))) ++j;
        if (j == display) {
            if (j >= sizeof out.font18 / sizeof(Glyph)) abort();
            out.font18[j] = source.font18[code];
            out.font16[j] = source.font16[code];
            out.font8[j] = source.font8[code];
            ++display;
        }
        out.display[i] = j;
        code = SHIP_RU_SIDE + letter;
        for (int compact = 0; compact <= 1; ++compact) {
            const Glyph *g = &(compact ? source.side8 : source.side9)[code];
            /* Codes below 100 select a different retail table at each size. */
            j = compact ? 100 : 0;
            while (j < side && memcmp(&out.side9[j], g, sizeof *g)) ++j;
            if (j == side) {
                if (j >= sizeof out.side9 / sizeof(Glyph)) abort();
                out.side9[side++] = *g;
            }
            (compact ? out.compact : out.side)[i] = j;
        }
    }
    out.metrics = ship_font_metrics;
    for (unsigned i = 0; i < sizeof out.metrics.raised / sizeof *out.metrics.raised; ++i) {
        ShipBearing *bearing = &out.metrics.raised[i];
        for (unsigned j = 0; j < 128; ++j) {
            if (ship_russian_letter(j + 128) + SHIP_RU_SIDE != bearing->glyph) continue;
            if (out.side[j] != out.compact[j]) abort();
            bearing->glyph = out.side[j];
            break;
        }
    }
    uint32_t layout_size = sizeof out;
    emit(&layout_size, sizeof layout_size);
    if (argc == 1) {
        emit(&out, sizeof out);
    } else {
        /* Emit layouts in script ID order. The TIMs and all glyph positions
         * are common. Keep native names readable before selecting a script. */
        if (argc != 3 || strcmp(argv[1], "--scripts")) abort();
        PsxFonts latin = out;
        for (unsigned i = 0; i < 128; ++i) {
            if (strchr(argv[2], i + 128)) continue;
            latin.display[i] = latin.side[i] = latin.compact[i] = 0xff;
        }
        const PsxFonts *layouts[SHIP_SCRIPT_COUNT] = {
            [SHIP_SCRIPT_LATIN] = &latin, [SHIP_SCRIPT_CYRILLIC] = &out,
        };
        for (unsigned i = 0; i < SHIP_SCRIPT_COUNT; ++i) {
            if (!layouts[i]) abort();
            emit(layouts[i], sizeof out);
        }
    }
    for (int i = 0; i < batch.count; ++i) emit(images[i], ship_asset_u32(bank + 4 + 4*i));
    free(batch.storage);
    return fflush(stdout) != 0;
}
