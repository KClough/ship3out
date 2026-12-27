#include "cyrillic.h"
#include "ship_abort.h"

uint8_t ship_russian_pair(uint8_t lead, uint8_t tail, int uppercase)
{
    static const uint8_t lower[] = {
#define LETTER(U, L, a, b, display, caps, small) b,
#include "languages/cyrillic.inc"
#undef LETTER
    };
    if ((lead != 0xd0 && lead != 0xd1) || (tail & 0xc0) != 0x80) return 0;
    unsigned unicode = (lead & 31) * 64 + (tail & 63);
    if (unicode == 0x401 || unicode == 0x451) return uppercase || unicode == 0x401 ? SHIP_CHAR_Ё : SHIP_CHAR_ё;
    if (unicode < 0x410 || unicode > 0x44f) return 0;
    unsigned letter = (unicode - 0x410) % 32;
    return uppercase || unicode < 0x430 ? 0x81 + letter : lower[letter];
}

size_t ship_russian_encode(void *destination, const char *utf8)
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
