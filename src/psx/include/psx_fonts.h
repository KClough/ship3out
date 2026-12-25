#ifndef SHIP_PSX_FONTS_H
#define SHIP_PSX_FONTS_H

#include "glyph.h"
#include "font_metrics.h"

/* One active layout occupies the omitted retail renderer's RAM.
 * Both side sizes share 48 outlines. The other 18 use Latin originals
 * at full size and pre-fitted outlines at compact size. */
typedef struct {
    u8 display[128], side[128], compact[128]; /* high bytes, 0xff for non-Cyrillic */
    Glyph font18[64 + 22], font8[64 + 22], font16[64 + 22];
    Glyph side9[100 + 48 + 18], side8[100], special8[64];
    ShipFontMetrics metrics;
} PsxFonts;
extern PsxFonts psx_fonts;

#endif
