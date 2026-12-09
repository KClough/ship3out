/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

void ship_text_map_symbols(uint8_t *text)
{
    int nonempty = *text != 0;
    if (nonempty) {
        do {
            uint8_t value = *text;
            switch (value) {
            case '<': *text = 4; break;
            case '>': *text = 5; break;
            case '~': *text = 6; break;
            case '#': *text = 7; break;
            }
        } while (*++text);
    }
}
