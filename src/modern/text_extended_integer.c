/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
#include "ship_abort.h"
void ship_text_extended_integer(ShipExtendedTextRenderer *ctx, int32_t value, int32_t x, int32_t y,
                                int32_t font, int32_t width, int32_t color, int32_t mode)
{
    int32_t digits[12], i = 0;
    if (width > 12)
        abort(); /* retail zero padding would overrun its twelve-slot buffer */
    if (value < 0) {
        value = (int32_t)(0u - (uint32_t)value);
        x = ship_text_extended(ctx, 0x28, x, y, font, 0x80, mode);
    }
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
        x = ship_text_extended(ctx, (int16_t)(digits[i] + 0x1a), x, y, font, color, mode);
}
