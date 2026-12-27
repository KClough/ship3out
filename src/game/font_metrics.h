#ifndef SHIP_FONT_METRICS_H
#define SHIP_FONT_METRICS_H

#include "cyrillic.h"

typedef struct { uint8_t first, second; int8_t adjustment; } ShipKern;
typedef struct { uint8_t glyph; int8_t top; } ShipBearing;
typedef struct {
    ShipBearing raised[2];
    ShipKern tab[1], side[14];
} ShipFontMetrics;

#ifndef SHIP_PSX
/* Build-host values use unpacked glyph indices. The disc tool remaps
 * bearings to the packed atlas. Kerning always uses wire bytes. */
#define PAIR(a, b, dx) {SHIP_CHAR_##a, SHIP_CHAR_##b, dx}
static const ShipFontMetrics ship_font_metrics = {
    .raised = {{SHIP_RU_SIDE + SHIP_LETTER_Й, -2}, {SHIP_RU_SIDE + SHIP_LETTER_Ё, -2}},
    .tab = {PAIR(Г, Л, -2)},
    .side = {
        PAIR(Г, О, -2), PAIR(Г, С, -2), PAIR(Г, о, -3), PAIR(Г, с, -3),
        PAIR(г, О, -2), PAIR(г, С, -2), PAIR(г, о, -1), PAIR(г, с, -1),
        PAIR(р, о, -1), PAIR(М, О, -1),
        PAIR(З, В, 1), PAIR(З, Е, 1), PAIR(З, Р, 1), PAIR(З, Ы, 1),
    },
};
#undef PAIR
#else
#define ship_font_metrics (psx_fonts.metrics)
#endif
#endif
