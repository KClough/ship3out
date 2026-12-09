/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
#include "ship_abort.h"
int32_t ship_text_integer(ShipTextRenderer *text, int32_t value, int32_t x, int32_t y, int32_t mode,
                          int32_t width)
{
    int32_t digits[12], i = 0;
    if (width > 12)
        abort();
    for (;;) {
        digits[i] = value % 10;
        value /= 10;
        if (!value) {
            if (i < width) {
                for (int32_t j = 1; j < width - i; ++j)
                    digits[i + j] = 0;
                i = width - 1;
            }
            break;
        }
        if (++i >= 5)
            abort(); /* retail would draw an unwritten sixth digit slot */
    }
    for (; i >= 0; --i)
        x = ship_text_glyph(text, (int16_t)(digits[i] + 0x1a), x, y, mode);
    return x;
}
void ship_text_number(ShipTextRenderer *text, int32_t value, int32_t fraction, int32_t x, int32_t y,
                      int32_t mode, int32_t width)
{
    x = ship_text_integer(text, value, x, y, mode, width);
    x = ship_text_glyph(text, 0x25, x, y, mode);
    ship_text_integer(text, fraction, x, y, mode, 2);
}
