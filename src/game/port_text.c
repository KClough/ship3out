#include "port_text.h"
#include "cyrillic.h"
#include "ship_abort.h"
#include "languages/de.h"
#include "languages/fr.h"
#include "languages/en.h"
#include "languages/it.h"
#include "languages/es.h"
#include "languages/ru.h"

/* The game thread owns the catalogue. Convert each language in place once,
 * not on every frame. Each literal has its own writable, exactly sized array. */
#define PORT_TEXT(key) [PORT_##key] = { \
    (char[]){DE_##key}, (char[]){FR_##key}, (char[]){EN_##key}, \
    (char[]){IT_##key}, (char[]){ES_##key}, (char[]){RU_##key} },
static char *const labels[PORT_TEXT_COUNT][6] = {
#include "languages/keys.inc"
};
#undef PORT_TEXT

static void encode_latin(char *label)
{
    uint8_t *out = (uint8_t *)label;
    for (const uint8_t *p = out; *p; ++p) {
        if (*p < 128) *out++ = *p;
        else {
            /* The side font addresses its Western accents by Latin-1 byte. */
            if ((*p != 0xc2 && *p != 0xc3) || (p[1] & 0xc0) != 0x80) abort();
            /* The retail accent table puts the ö glyph at 0xf5. */
            uint8_t latin = ((*p & 3) << 6) | (p[1] & 63);
            *out++ = latin == 0xf6 ? 0xf5 : latin;
            ++p;
        }
    }
    *out = 0;
}

const char *ship_port_text(unsigned selector, ShipPortText key)
{
    /* Table 5 is a legacy alternate, not the sixth language on screen. */
    unsigned column = selector == SHIP_LANGUAGE_RUSSIAN ? 5 : selector < 5 ? selector : 2;
    static unsigned encoded;
    if (!(encoded & (1u << column))) {
        for (unsigned i = 1; i < PORT_TEXT_COUNT; ++i) {
            char *label = labels[i][column];
            if (selector == SHIP_LANGUAGE_RUSSIAN) ship_russian_encode(label, label);
            else encode_latin(label);
        }
        encoded |= 1u << column;
    }
    return labels[key][column];
}
