#ifndef GLYPH_H
#define GLYPH_H

#include <psyz/types.h>

/* One glyph of a font's layout table: texture origin and width. */
typedef struct {
    s16 u;
    s16 v;
    s16 width;
} Glyph;

#endif
