#ifndef SHIP_GAME_CYRILLIC_H
#define SHIP_GAME_CYRILLIC_H

#include <stddef.h>
#include <stdint.h>

#include "language_catalog.h"

enum {
#define LETTER(U, L, a, b, display, caps, small) SHIP_LETTER_##U,
#include "languages/cyrillic.inc"
#undef LETTER
    SHIP_RU_LETTERS
};
enum {
#define LETTER(U, L, a, b, display, caps, small) SHIP_CHAR_##U = a, SHIP_CHAR_##L = b,
#include "languages/cyrillic.inc"
#undef LETTER
};

/* One byte per letter, as required by the fixed-width NFE records. Keep
 * Latin-1 accents and the degree sign available to the side fonts. */
enum { SHIP_RU_FIRST = 64, SHIP_RU_SIDE = 100 };

static inline int ship_russian_letter(uint8_t c)
{
    static const uint8_t index[128] = {
#define LETTER(U, L, a, b, display, caps, small) \
        [a-128] = SHIP_LETTER_##U + 1, [b-128] = SHIP_RU_LETTERS + SHIP_LETTER_##U + 1,
#include "languages/cyrillic.inc"
#undef LETTER
    };
    return c < 128 ? -1 : index[c-128] - 1;
}

/* Returns zero for unsupported or incomplete UTF-8 in track metadata. */
uint8_t ship_russian_pair(uint8_t lead, uint8_t tail, int uppercase);

/* Source literals only: ASCII, А..Я, а..я and Ёё. NULL measures the result. */
size_t ship_russian_encode(void *destination, const char *utf8);
#endif
