#ifndef SHIP_PSX_FONTS_H
#define SHIP_PSX_FONTS_H

#include "glyph.h"

/* disc.py installs these read-only tables in the omitted retail renderer.
 * The two label sizes share all new glyphs; only their Latin UVs differ. */
typedef struct {
    u8 display[128], side[128]; /* high bytes, 0xff for non-Cyrillic */
    Glyph font18[64 + 22], font8[64 + 22], font16[64 + 22];
    Glyph side9[100 + 48], side8[100], special8[64];
} PsxFonts;
extern const PsxFonts psx_fonts;

#endif
