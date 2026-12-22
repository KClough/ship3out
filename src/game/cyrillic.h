#ifndef SHIP_GAME_CYRILLIC_H
#define SHIP_GAME_CYRILLIC_H

#include <stddef.h>
#include <stdint.h>

/* Selector 5 is the unmodified alternate retail table. */
enum { SHIP_LANGUAGE_RUSSIAN = 6 };

/* One byte per letter, as required by the fixed-width NFE records. Keep
 * Latin-1 accents and the degree sign available to the side fonts. */
enum { SHIP_RU_LETTERS = 33, SHIP_RU_FIRST = 64, SHIP_RU_SIDE = 100 };

static inline int ship_russian_letter(uint8_t c)
{
    if (c <= 0x80) return -1;
    if (c <= 0xa0) return c - 0x81;
    if (c >= 0xa2 && c <= 0xaf) return 33 + c - 0xa2;
    if (c >= 0xb1 && c <= 0xbe) return 47 + c - 0xb1;
    switch (c) {
    case 0xc2: return 61;
    case 0xce: return 62;
    case 0xc5: return 63;
    case 0xc6: return 64;
    case 0xca: return 65;
    case 0xcb: return 32;
    default: return -1;
    }
}

/* Returns zero for unsupported or incomplete UTF-8 in track metadata. */
uint8_t ship_russian_pair(uint8_t lead, uint8_t tail, int uppercase);

/* Source literals only: ASCII, А..Я, а..я and Ёё. NULL measures the result. */
size_t ship_russian_encode(void *destination, const char *utf8);

/* Only call on source literals, never on retail messages or device names. */
static inline const char *ship_russian_label(char *out, const char *source)
{
    ship_russian_encode(out, source);
    return out;
}
#endif
