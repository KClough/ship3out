/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "text.h"
#include <stdbool.h>
#include "ship_abort.h"
static int32_t extended_string(ShipExtendedTextRenderer *ctx, const uint8_t *text, int32_t x, int32_t y,
                               int32_t font, int32_t color, int32_t shade, bool clip, int32_t left, int32_t right)
{
    static const uint8_t accents[41] = {
        0xe0, 0xe1, 0xe2, 0xe4, 0xe8, 0xe9, 0xea, 0xeb, 0xec, 0xed, 0xee, 0xef, 0xf2, 0xf3,
        0xf4, 0xf5, 0xf9, 0xfa, 0xfb, 0xfc, 0xe7, 0xf1, 0xc0, 0xc1, 0xc4, 0xc8, 0xc9, 0xcc,
        0xcd, 0xd2, 0xd3, 0xd6, 0xd9, 0xda, 0xdc, 0xc7, 0xd1, 0xdf, 0xb0, 0xa1, 0xbf,
    };
    static const uint8_t accent_glyphs[41] = {
        0,  1,  2,  3,  4,  5,  6,  6,  7,  8,  9,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
        19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 37, 38, 39,
    };
    const int32_t start = (int16_t)x;
    const bool side = (font == 8 || font == 9) &&
        ((color >= 6 && color <= 9) || (color >= SHIP_TEXT_SIDE_DISABLED && color <= SHIP_TEXT_SIDE_MUTED));
    int32_t code = 0; /* Unmapped characters repeat the previous code. */
    for (;;) {
        uint8_t c = *text++;
        /* The marquee shows music labels (game_music.c): of their characters this font lacks
         * '_' (a character with no glyph) and '='. */
        if (clip && (c == '_' || c == '=')) c = '.';
        if (c == ' ') {
            int gap = color == SHIP_TEXT_TAB ? 4 : 12;
            if (side) {
                int letter = ship_russian_letter(*text);
                if (letter >= SHIP_RU_LETTERS) gap = 5;
                else gap = (letter >= 0 || (*text >= 'A' && *text <= 'Z')) ? 12 - font : 2;
            }
            x = (int32_t)((uint32_t)x + gap);
            continue;
        }
        if (c == 0)
            return (int32_t)((uint32_t)x - (uint32_t)start);
        int32_t mode = color;
        int32_t face = font;
#ifdef SHIP_PSX
        if (c >= 128 && psx_fonts.display[c-128] != 0xff) {
            code = side ? psx_fonts.side[c-128] : psx_fonts.display[c-128];
#else
        int letter = ship_russian_letter(c);
        if (letter >= 0) {
            code = side ? SHIP_RU_SIDE + letter : SHIP_RU_FIRST + letter % SHIP_RU_LETTERS;
#endif
            if (side && font == 9) face = SHIP_TEXT_COMPACT_RU;
            goto draw;
        }
        if (c == '/')
            code = 38;
        else if (c == ':')
            code = 36;
        else if (c == '-')
            code = 40;
        else if (c == '[')
            code = 46;
        else if (c == ']')
            code = 47;
        else if (c >= 'A')
            code = c - 'A';
        else if (c >= '0')
            code = c - 22;
        if (side) {
            switch (c) {
            case '^': code = 82; break;
            case '?': code = 76; break;
            case '[': code = 77; break;
            case ']': code = 78; break;
            case ';': code = 79; break;
            case '.': code = 37; break;
            case '+': code = 39; break;
            case '%': code = 41; break;
            }
            if (c >= 'A' && c <= 'Z')
                code = c - 23;
            else if (c >= 'a' && c <= 'z')
                code = c - 'a';
            else if (c >= 4 && c <= 7)
                code = c + 76;
            else
                for (unsigned i = 0; i < sizeof accents; ++i)
                    if (accents[i] == c) {
                        /* Font 9 has no 0x900/0x901 glyphs: retail would
                         * draw from unset registers. */
                        if (font == 9)
                            abort();
                        mode = color == 6 || color == 7 ? 0x900 : 0x901;
                        code = accent_glyphs[i];
                        break;
                    }
        }
        if (font == 16) {
            if (c >= 4 && c <= 7)
                code = c + 38;
            else if (c == ':')
                code = 36;
            else if (c == '.')
                code = 37;
            else if (c == '%')
                code = 41;
            else if (c == '+')
                code = 39;
            else if (c == '[')
                code = 46;
            else if (c == ']')
                code = 47;
            else if (c == '_')
                code = 48;
        }
    draw:
        x = clip ? ship_text_side_clip(ctx, code, x, y, shade, mode, left, right)
                 : ship_text_extended(ctx, code, x, y, face, shade, mode);
        /* At tab size the diagonal of Л fits beneath Г's arm. */
        if (color == SHIP_TEXT_TAB && c == 0x84 && *text == 0x8c) x -= 2;
        else if (side && (c == 0x84 || c == 0xa5)) { /* Г, г */
            if (*text == 0x8f || *text == 0x92) x -= 2; /* О, С */
            if (*text == 0xb1 || *text == 0xb4) x -= c == 0x84 ? 3 : 1; /* о, с */
        } else if (side && ((c == 0xb3 && *text == 0xb1) || (c == 0x8d && *text == 0x8f))) { /* ро, МО */
            x = (int32_t)((uint32_t)x - 1);
        } else if (side && c == 0x88 && (*text == 0x83 || *text == 0x86 || *text == 0x91 || *text == 0x9c)) {
            /* З borrows digit 3, whose bowl touches the stem of В, Е, Р or Ы. */
            x = (int32_t)((uint32_t)x + 1);
        }
    }
}

int32_t ship_text_extended_string(ShipExtendedTextRenderer *ctx, const uint8_t *text, int32_t x, int32_t y,
                                  int32_t font, int32_t color, int32_t shade)
{
    return extended_string(ctx, text, x, y, font, color, shade, false, 0, 0);
}

int32_t ship_text_side_width(ShipExtendedTextRenderer *ctx, const uint8_t *text, int32_t mode)
{
    return extended_string(ctx, text, 0, 0, 8, mode, 0, true, 0, 0);
}

void ship_text_side_marquee(ShipExtendedTextRenderer *ctx, const uint8_t *text, int32_t x, int32_t right,
                            int32_t y, int32_t mode, int32_t shade, unsigned fields)
{
    const int32_t offset = fields > 60 ?
        ship_text_marquee_offset(ship_text_side_width(ctx, text, mode) - (right - x - 4), fields) : 0;
    extended_string(ctx, text, x - offset, y, 8, mode, shade, true, x, right);
}
