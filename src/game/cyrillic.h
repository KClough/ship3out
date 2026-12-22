#ifndef SHIP_GAME_CYRILLIC_H
#define SHIP_GAME_CYRILLIC_H

#include <stddef.h>
#include <stdint.h>
#include "ship_abort.h"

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
static inline uint8_t ship_russian_pair(uint8_t lead, uint8_t tail, int uppercase)
{
    static const uint8_t lower[] = {
        0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xab,0xac,0xad,0xae,0xaf,
        0xb1,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xbb,0xbc,0xbd,0xbe,
        0xc2,0xce,0xc5,0xc6,0xca
    };
    if ((lead != 0xd0 && lead != 0xd1) || (tail & 0xc0) != 0x80) return 0;
    unsigned unicode = (lead & 31) * 64 + (tail & 63);
    if (unicode == 0x401 || unicode == 0x451) return uppercase || unicode == 0x401 ? 0xcb : lower[32];
    if (unicode < 0x410 || unicode > 0x44f) return 0;
    unsigned letter = (unicode - 0x410) % 32;
    return uppercase || unicode < 0x430 ? 0x81 + letter : lower[letter];
}

/* Source literals only: ASCII, А..Я, а..я and Ёё. NULL measures the result. */
static inline size_t ship_russian_encode(void *destination, const char *utf8)
{
    uint8_t *out = destination;
    size_t length = 0;
    for (const uint8_t *p = (const uint8_t *)utf8; *p; ++p) {
        uint8_t c = *p;
        if (c >= 128) {
            c = ship_russian_pair(c, *++p, 0);
            if (!c) abort();
        }
        if (out) out[length] = c;
        ++length;
    }
    if (out) out[length] = 0;
    return length;
}

/* Only call on source literals, never on retail messages or device names. */
static inline const char *ship_russian_label(char *out, const char *source)
{
    ship_russian_encode(out, source);
    return out;
}
#endif
