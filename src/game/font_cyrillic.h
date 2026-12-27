/* Extend the unpacked 4-bit font page before upload. Each group of TIMs
 * writes the same rectangle with different CLUTs; edit only its final copy.
 * The existing glyphs, palettes and texture selectors stay in place. */
#ifndef SHIP_GAME_FONT_CYRILLIC_H
#define SHIP_GAME_FONT_CYRILLIC_H

#include "asset.h"
#include "text_resources.h"
#include <stdbool.h>
#include <stdlib.h>

/* Square display face: two-texel stems, square counters and 45-degree
 * diagonals. Side labels use the same skeleton with fractional coverage. */
static bool russian_ink(unsigned letter, int x, int y, int w, int h, int sx, int sy)
{
    const bool left = x < sx, right = x >= w - sx;
    const bool center = abs(2*x + 1 - w) < sx + 1;
    const bool top = y < sy, bottom = y >= h - sy;
    const bool mid = abs(2*y + 1 - h) < sy + 1;
    const bool down = abs((2*x + 1)*h - (2*y + 1)*w) <= sx*h + sy*w/2;
    const bool up = abs((2*x + 1)*h - (2*h - 2*y - 1)*w) <= sx*h + sy*w/2;
    if (y < 0) {
        if (letter == SHIP_LETTER_Й) {
            if (h == 5) return y == -2 && !left && !right;
            /* Two raised ends, one low centre and a clear row above И. */
            int edge = x < w-1-x ? x : w-1-x;
            if (sy == 2) return edge >= sx && (y == -3 ? edge < 2*sx : y == -2 && edge >= 2*sx-1);
            return edge >= sx && (y < -sy ? edge < 2*sx : y < -sy/2 && edge >= 2*sx-2);
        }
        if (letter == SHIP_LETTER_Ё) {
            /* Keep a clear pixel between the dots even on a narrow ё. */
            int inset = (w - 3*sx)/2;
            int edge = x < w-1-x ? x : w-1-x;
            return y < -sy && edge >= inset && edge < inset+sx;
        }
        return false;
    }
    /* Only Д, Ц and Щ have feet below the baseline. */
    if (y >= h) return (letter == SHIP_LETTER_Д && (left || right)) ||
        ((letter == SHIP_LETTER_Ц || letter == SHIP_LETTER_Щ) && right);
    switch (letter) {
    case SHIP_LETTER_Б: return left || top || mid || bottom || (right && y >= h/2); /* Б */
    case SHIP_LETTER_Г: return left || top; /* Г */
    case SHIP_LETTER_Д: { /* Д: balanced feet with a narrower counter above them. */
        int inset = w >= 6*sx || sx == 1 ? sx : sx/2;
        return bottom || (x >= inset && x < w-inset && (top || x < inset+sx || x >= w-inset-sx));
    }
    case SHIP_LETTER_З: return right || top || mid || bottom; /* З */
    case SHIP_LETTER_Л: return right || up; /* Л */
    case SHIP_LETTER_П: return left || right || top; /* П */
    case SHIP_LETTER_Т: return center || top; /* Т */
    case SHIP_LETTER_У: return up || (down && y < h/2); /* У */
    case SHIP_LETTER_Ф: /* Ф: cap-height bowl with only the central stem below it. */
        return center || (!bottom && (left || right || top || y >= h-2*sy));
    case SHIP_LETTER_Ц: /* Ц: the foot projects one pixel past the right stem. */
        return left || bottom || (x >= w-sx-sy && x < w-sy);
    case SHIP_LETTER_Ч: return right || mid || (left && y < h/2); /* Ч */
    case SHIP_LETTER_Ъ: return (top && x < 2*sx) || (x >= sx &&
        (x < 2*sx || mid || bottom || (right && y >= h/2))); /* Ъ */
    case SHIP_LETTER_Ы: { /* Ы: leave a counter and a gap even in seven pixels. */
        int stroke = w < 5*sx ? 3*sx/4 : sx;
        int bowl = w - 2*stroke;
        return x < stroke || x >= w-stroke || (x < bowl &&
            (mid || bottom || (x >= bowl-stroke && y >= h/2)));
    }
    case SHIP_LETTER_Ю: { /* Ю */
        int stroke = w < 5*sx ? 3*sx/4 : sx;
        return x < stroke || x >= w-stroke || (mid && x < 2*stroke) ||
            (x >= 2*stroke && (x < 3*stroke || top || bottom));
    }
    default: abort();
    }
}

/* Read a stroke from the original TIM, not a re-drawn approximation. */
static int russian_texel(const u8 *tim, Glyph source, int x, int y)
{
    int u = source.u + x;
    int row = source.v + 256 - ship_asset_u16(tim + 58) + y;
    return (tim[64 + row * 2 * ship_asset_u16(tim + 60) + u/2] >> (4*(u&1))) & 15;
}

static void russian_put(u8 *row, int u, int index)
{
    int shift = (u & 1)*4;
    row[u/2] = (row[u/2] & ~(15 << shift)) | (index << shift);
}

/* Display TIMs have a one-texel left bearing. The main strokes occupy
 * a square below the ascenders, including in the five-pixel face. */
static int display_stroke(const u8 *tim, const Glyph *face, char latin, int x, int y)
{
    Glyph g = face[latin - 'A'];
    return russian_texel(tim, g, x+1, y + (face[0].width == 5 ? 2 : 3));
}

/* Return -1 where the shared skeleton supplies a tail, accent or a
 * shape with no Latin source. The palette index of clear pixels is stem. */
static int russian_display(const u8 *tim, const Glyph *face, unsigned letter,
                           int x, int y, int w, int h, int stem)
{
    int mirror = w-1-x;
    int edge = x < mirror ? x : mirror;
    int mid = (h-stem)/2;
    bool bar = y >= mid && y < mid+stem;
    if (y < 0 || y >= h) return -1;
    switch (letter) {
    case SHIP_LETTER_Б: case SHIP_LETTER_В: case SHIP_LETTER_Ь: case SHIP_LETTER_Я: { /* Б В Ь Я: fit P's bowl into half the body. */
        if (letter == SHIP_LETTER_Б && y < stem) return display_stroke(tim, face, 'E', x, y);
        if (letter != SHIP_LETTER_В && letter != SHIP_LETTER_Я && y < mid)
            return x < stem ? display_stroke(tim, face, 'I', x, y) : stem;
        if (letter == SHIP_LETTER_Я && y >= mid+stem) {
            int leg = h-1-y;
            return mirror < stem || (x >= leg && x < leg+stem+(leg > 0)) ? 0 : stem;
        }
        /* A stepped upper bowl distinguishes В from the rectangular 8. */
        if (letter == SHIP_LETTER_В && y < mid) {
            if (x == w-1) return stem;
            if (x >= w-stem-1) ++x;
        }
        int row = bar ? y-mid : (y >= h-stem || y < stem) ? y : stem;
        if (letter == SHIP_LETTER_Ь) row = h-1-row;
        return display_stroke(tim, face, 'P', letter == SHIP_LETTER_Я ? mirror : x, row);
    }
    case SHIP_LETTER_Ж: /* Ж: the angular K has a flat foot, so use X with a shared stem. */
        return edge >= (w-stem)/2 ? 0 : display_stroke(tim, face, 'X', x, y);
    case SHIP_LETTER_И: case SHIP_LETTER_Й: /* И Й */
        return x < stem ? 0 : display_stroke(tim, face, 'N', mirror, (y*(h-stem)+h/2)/h);
    case SHIP_LETTER_Н: /* Н */
        if (edge < stem) return display_stroke(tim, face, 'I', edge, y);
        return bar ? display_stroke(tim, face, 'O', x, y-mid) : stem;
    case SHIP_LETTER_П: return display_stroke(tim, face, 'O', x, y < stem ? y : stem); /* П */
    case SHIP_LETTER_Ц: return display_stroke(tim, face, 'U', x, y); /* Ц */
    case SHIP_LETTER_Щ: return display_stroke(tim, face, 'W', x, y); /* Щ: Ш with a descender. */
    case SHIP_LETTER_Э: return display_stroke(tim, face, 'C', mirror, bar && x >= 2*stem ? y-mid : y); /* Э */
    case SHIP_LETTER_Ю: /* Ю: crop the middle of O, keeping both stems at their original weight. */
        if (x < stem) return display_stroke(tim, face, 'I', x, y);
        if (x < 2*stem) return bar ? display_stroke(tim, face, 'O', x, y-mid) : stem;
        return display_stroke(tim, face, 'O', x < 3*stem ? x-2*stem : x, y);
    case SHIP_LETTER_Ё: return display_stroke(tim, face, 'E', x, y); /* Ё */
    default: return -1;
    }
}

static int russian_side(const u8 *tim, const Glyph *face, unsigned letter, int x, int y, int w, int h, bool lower)
{
    /* The small face has rounded, antialiased bowls. Keep the original
     * x-height and ascender of б rather than shrinking a capital Б. */
    if (lower && (letter == SHIP_LETTER_Б || letter == SHIP_LETTER_Ё) && y < h) {
        if (letter == SHIP_LETTER_Б && y < 0) {
            if (y == -2) return x == 0 ? 15 : x == 1 ? 6 : 0;
            return x < 2 ? 1 : 15;
        }
        if (y >= 0) {
            Glyph g = face[(letter == SHIP_LETTER_Б ? 'o' : 'e') - 'a'];
            if (letter == SHIP_LETTER_Б && !y && x < 2) return 1;
            return russian_texel(tim, g, (2*x+1)*g.width/(2*w), y+2);
        }
    }
    if (letter == SHIP_LETTER_Ф) {
        if (y < 0 || y >= h) return 15;
        int distance = abs(x - w/2);
        if (!distance) return 0;
        if (lower) {
            if (!y || y == h-1) return distance == 1 ? 9 : 15;
            return russian_texel(tim, face['o' - 'a'], x+1, 2*y);
        }
        /* Ф: mirror O's left shoulder and skip a column inside the
         * curve so both counters stay open next to the shared stem. */
        static const u8 rows[] = {0, 1, 3, 5, 6};
        int u = distance > 2 ? 5-distance : 6-distance;
        int bowl = y < 5 ? russian_texel(tim, face[42 + 'O' - 'A'], u, rows[y]) : 15;
        return distance == 1 && bowl > 7 ? 7 : bowl;
    }
    if (y < 0 || y >= h) return -1;
    if (letter == SHIP_LETTER_Ш || letter == SHIP_LETTER_Щ) { /* Ш Щ: keep both counters open. */
        static const u8 upper_stems[] = {1, 5, 15, 10, 0};
        static const u8 lower_stems[] = {0, 9, 14, 0};
        int edge = x < w/2 ? x : w-1-x;
        if (y == h-1) return edge == 0 ? 1 : 0;
        return (lower ? lower_stems : upper_stems)[edge];
    }
    if (lower && (letter == SHIP_LETTER_М || letter == SHIP_LETTER_Н)) {
        /* Half of each seven-pixel glyph, from the left stem to the
         * centre. Use the side TIM's coverage levels (15 is clear). */
        static const u8 em[5][4] = {
            {1, 2,14,15}, {0, 0, 8,15}, {0, 3, 0, 8}, {0, 4,10, 0}, {0, 4,15,15},
        };
        static const u8 en[5][4] = {
            {1, 3,15,15}, {0, 4,15,15}, {0, 0, 0, 0}, {0, 4,15,15}, {1, 3,15,15},
        };
        return (letter == SHIP_LETTER_М ? em : en)[y][x < w/2 ? x : w-1-x];
    }
    if ((letter >= SHIP_LETTER_Ъ && letter <= SHIP_LETTER_Ь) || (lower && letter == SHIP_LETTER_Р)) {
        /* Ъ and Ы compress the middle of Ь to make room for the arm
         * or second stem. At x-height the counters need hand fitting. */
        if (letter == SHIP_LETTER_Ъ) {
            if (x < 2) return y ? 15 : 2-x;
            if (lower && y >= 2) {
                static const u8 bowl[3][5] = {
                    {0, 1, 2, 4, 10}, {0, 6, 15, 6, 1}, {1, 1, 2, 4, 10},
                };
                return bowl[y-2][x-2];
            }
            if (x < 4) x -= 2;
        } else if (letter == SHIP_LETTER_Ы) {
            if (lower) {
                static const u8 yeru[5][7] = {
                    {1, 5,15,15,15,5,1}, {0, 5,15,15,15,5,0}, {0,1,2,6,15,5,0},
                    {0, 7,13, 0,15,5,0}, {1, 1, 2, 6,15,5,1},
                };
                return yeru[y][x];
            }
            if (x >= w-3) return x == w-3 ? 15 : x == w-2 ? 3 : 1;
            if (x >= 2) x += 3;
        }
        Glyph p = face[42 + 'P' - 'A'];
        if (letter != SHIP_LETTER_Р) y = h-1-y;
        if (!lower) return russian_texel(tim, p, x, y);
        static const u8 rows[] = {0, 2, 3, 5, 6};
        return russian_texel(tim, p, x < 2 ? x : x+2, rows[y]);
    }
    if (letter == SHIP_LETTER_Б) {
        /* Б: keep Е's top bar and reflect Р's bowl vertically. */
        if (y < 2) return russian_texel(tim, face[42 + 'E' - 'A'], x, y);
        if (y == 2) return russian_texel(tim, face[42 + 'E' - 'A'], x, 4);
        return russian_texel(tim, face[42 + 'P' - 'A'], x, h-1-y);
    }
    if (!lower && letter == SHIP_LETTER_Ч) {
        /* Ч: keep both uprights and the crossbar of Н, drop its left leg. */
        if (y > h/2 && x < w/2) return 15;
        Glyph n = face[42 + 'H' - 'A'];
        return russian_texel(tim, n, x < w/2 ? x : x + n.width - w, y);
    }
    if (!lower && (letter == SHIP_LETTER_Г || letter == SHIP_LETTER_П)) {
        /* Г shifts T's stem left; П mirrors that stem at the right edge. */
        if (letter == SHIP_LETTER_П && x > w/2) x = w-1-x;
        Glyph t = face[42 + 'T' - 'A'];
        int stem = (t.width - 2) / 2;
        return russian_texel(tim, t, x < 3 ? stem + x : x < 6 ? x - 3 : x, y);
    }
    if (letter == SHIP_LETTER_Э) {
        /* Э: mirror С's antialiased bowl and join Е's crossbar to it. */
        Glyph c = face[lower ? 'c' - 'a' : 42 + 'C' - 'A'];
        int row = y + (lower ? 2 : 0);
        int bowl = russian_texel(tim, c, (2*(w-1-x)+1)*c.width/(2*w), row);
        if (x < w/3 || y < 2 || y > h/2) return bowl;
        Glyph e = face[lower ? 'e' - 'a' : 42 + 'E' - 'A'];
        int bar = russian_texel(tim, e, x, row);
        return bar < bowl ? bar : bowl;
    }
    char latin;
    switch (letter) {
    case SHIP_LETTER_В: latin = 'B'; break;
    case SHIP_LETTER_Ж: case SHIP_LETTER_К: latin = 'K'; break; /* Ж, к (no Latin k ascender) */
    case SHIP_LETTER_И: case SHIP_LETTER_Й: latin = 'N'; break;
    case SHIP_LETTER_Я: latin = 'R'; break;
    case SHIP_LETTER_Ё: latin = 'E'; break;
    default: return -1;
    }
    Glyph g = face[42 + latin - 'A'];
    int mirror = w-1-x;
    int u = letter == SHIP_LETTER_Я || letter == SHIP_LETTER_И || letter == SHIP_LETTER_Й ? mirror : x;
    if (letter == SHIP_LETTER_Ж) {
        /* Fold K around a shared stem: two columns for Ж, one for ж. */
        int arm = (w-1)/2;
        u = arm - (x < mirror ? x : mirror);
        u = u == 0 ? 1 : 4 + (u-1)*(g.width-5)/(arm-1);
    } else u = (2*u+1)*g.width/(2*w);
    return russian_texel(tim, g, u, (2*y+1)*7/(2*h));
}

static void russian_stamp(ShipTextureBatch *batch, unsigned image, Glyph g, unsigned letter,
                          int height, bool side, bool lower, const Glyph *face)
{
    u8 *tim = batch->images[image];
    int stride = 2 * ship_asset_u16(tim + 60);
    int row = g.v + 256 - ship_asset_u16(tim + 58);
    int start = side ? (lower || letter == SHIP_LETTER_Й || letter == SHIP_LETTER_Ё ? 2 : 0) : height == 8 ? 2 : 3;
    /* Put the accents above full-height И and Е, not inside their caps. */
    int body = side ? (lower ? 5 : 7) : height == 8 ? 5 : height - 6;
    int scale = side ? 4 : 1;
    int stem = height == 8 ? 1 : 2;
    const u8 *source = batch->images[side ? 13 : height == 18 ? 5 : height == 16 ? 19 : 11];
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x <= g.width; ++x) {
            int index = side ? 15 : stem;
            /* Side letters leave the advance pixel on the right, like
             * the retail Latin glyphs they share a line with. */
            const int column = side ? x : x-1;
            if (column >= 0 && column < g.width)
                index = side ? russian_side(source, face, letter, column, y-start, g.width, body, lower)
                             : russian_display(source, face, letter, column, y-start, g.width, body, stem);
            if (index < 0) {
                int ink = 0;
                for (int dy = 0; dy < scale; ++dy)
                    for (int dx = 0; dx < scale; ++dx)
                        ink += russian_ink(letter, column*scale + dx, (y-start)*scale + dy,
                                           g.width*scale, body*scale, side ? 7 : stem, side ? 4 : stem);
                index = side ? 15 - (ink*15 + 8)/16 : ink ? 0 : stem;
            }
            russian_put(tim + 64 + (row + y)*stride, g.u + x, index);
        }
    }
}

/* The compact Latin originals are a row too short. Sample the taller
 * outlines at texel centres, keeping the compact advance and bearing. */
static void russian_compact(ShipTextureBatch *batch, unsigned image, Glyph g, Glyph source)
{
    u8 *tim = batch->images[image];
    int stride = 2 * ship_asset_u16(tim + 60);
    int row = g.v + 256 - ship_asset_u16(tim + 58);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x <= g.width; ++x) {
            int sx = (2*x + 1)*(source.width + 1) / (2*(g.width + 1));
            russian_put(tim + 64 + (row + y)*stride, g.u + x,
                        russian_texel(batch->images[13], source, sx, y));
        }
    }
}

static void ship_font_cyrillic(ShipFontLayouts *fonts, ShipTextureBatch *batch)
{
    static const struct { char display, cap, small; } donors[] = {
#define LETTER(U, L, a, b, display, caps, small) {display, caps, small},
#include "languages/cyrillic.inc"
#undef LETTER
    };
    unsigned slot = 0;
    int medium_x = 88, spill_x = 176;
    for (int i = 0; i < SHIP_RU_LETTERS; ++i) {
        int code = SHIP_RU_FIRST + i;
        if (donors[i].display != '.') {
            int latin = ship_text_code(donors[i].display, 0, 0);
            fonts->font18[code] = fonts->font18[latin];
            fonts->font16[code] = fonts->font16[latin];
            fonts->font8[code] = fonts->font8[latin];
            /* Г shares the cap line and stem of R, but has a shorter arm. */
            if (i == SHIP_LETTER_Г) {
                fonts->font18[code].width -= 2;
                fonts->font16[code].width -= 2;
                fonts->font8[code].width -= 1;
            }
            continue;
        }
        /* The accent TIM also holds the last large glyphs and two rows
         * of side labels. Reserve u=255 for the quad edge. */
        Glyph big = slot < 11 ? (Glyph){104 + 13*slot, 41, 12} : (Glyph){24 + 13*(slot-11), 237, 12};
        /* Row 133 is also the bottom of the retail punctuation. Only
         * share it with blank padding: Й and Ё need their full height. */
        bool spill = i == SHIP_LETTER_Й || i == SHIP_LETTER_Ё || medium_x + 11 > 255;
        Glyph medium = spill ? (Glyph){spill_x, 204, 10} : (Glyph){medium_x, 133, 10};
        if (spill) spill_x += 11;
        else medium_x += 11;
        Glyph tiny = {6*slot, 94, 5};
        russian_stamp(batch, slot < 11 ? 5 : 24, big, i, 18, false, false, fonts->font18);
        russian_stamp(batch, spill ? 21 : 19, medium, i, 16, false, false, fonts->font16);
        russian_stamp(batch, 26, tiny, i, 8, false, false, fonts->font8);
        fonts->font18[code] = big;
        fonts->font16[code] = medium;
        fonts->font8[code] = tiny;
        ++slot;
    }
    /* Side glyphs have two spare rows for descenders or a raised breve. */
    int u = 12;
    /* Pack after the tiny display glyphs, then into the gap between
     * the large and side glyphs in the accent TIM. */
    int compact = 6*slot;
    int accent = 24 + 13*(slot-11);
    slot = 0;
    for (int i = 0; i < 2*SHIP_RU_LETTERS; ++i) {
        bool lower = i >= SHIP_RU_LETTERS;
        int letter = i % SHIP_RU_LETTERS, code = SHIP_RU_SIDE + i;
        char latin = lower ? donors[letter].small : donors[letter].cap;
        if (latin != '.') {
            int original = latin == '3' ? 29 : lower ? latin - 'a' : latin - 'A' + 42;
            int width = fonts->side8[original].width;
            bool fits = compact + width < 255;
            Glyph g = {fits ? compact : accent, fits ? 94 : 237, width};
            if (fits) compact += width + 1;
            else {
                accent += width + 1;
                if (accent > 191) abort();
            }
            russian_compact(batch, fits ? 26 : 24, g, fonts->side9[original]);
            fonts->side8[code] = g;
            fonts->side9[code] = fonts->side9[original];
            continue;
        }
        Glyph g;
        unsigned image;
        if (slot < 25) {
            int width = letter == SHIP_LETTER_Ж ? 10 : slot < 21 ? 9 : 7;
            g = (Glyph){u, 149, width};
            u += width + 1;
            image = 19;
        } else if (slot < 32) g = (Glyph){192 + (slot-25)*8, 185, 7}, image = 13;
        else if (slot < 40) g = (Glyph){191 + (slot-32)*8, 237, 7}, image = 24;
        else g = (Glyph){191 + (slot-40)*8, 246, 7}, image = 24;
        russian_stamp(batch, image, g, letter, 9, true, lower, fonts->side9);
        fonts->side8[code] = fonts->side9[code] = g;
        ++slot;
    }
}
#endif
