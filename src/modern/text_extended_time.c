/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
/* Retail x arithmetic wraps. */
static int32_t add(int32_t x, int32_t step)
{
    return (int32_t)((uint32_t)x + (uint32_t)step);
}
static int32_t spacing(int32_t font)
{
    return font == 18 ? 26 : font == 16 ? 22 : 12;
}
int32_t ship_text_extended_time(ShipExtendedTextRenderer *ctx, int32_t time, int32_t x, int32_t y,
                                int32_t font, int32_t fraction_font, uint8_t flags, int32_t color,
                                int32_t mode)
{
    if (time < 0) {
        x = ship_text_extended(ctx, 0x28, x, y, font, 0x80, mode);
        x = ship_text_extended(ctx, 0x28, add(x, 4), y, font, 0x80, mode);
        x = ship_text_extended(ctx, 0x28, x, y, font, 0x80, mode);
        x = ship_text_extended(ctx, 0x28, add(x, 4), y, fraction_font, 0x80, mode);
        return ship_text_extended(ctx, 0x28, x, y, fraction_font, 0x80, mode);
    }
    const int32_t hundredths = time % 10, tenths = time / 10 % 10;
    time /= 100;
    const int32_t seconds = time % 60, minutes = time / 60;
    const int32_t step = spacing(font);
    if (!(flags & 2)) {
        const int32_t digits[2] = {minutes % 10, minutes / 10 % 10};
        for (int32_t i = flags & 1 ? 0 : 1; i >= 0; --i) {
            ship_text_extended(ctx, digits[i] + 0x1a, x, y, font, color, mode);
            x = add(x, step);
        }
        x = ship_text_extended(ctx, 0x24, x, y, font, 0x80, mode);
    }
    const int32_t digits[2] = {seconds % 10, seconds / 10};
    for (int32_t i = 1; i >= 0; --i) {
        ship_text_extended(ctx, digits[i] + 0x1a, x, y, font, color, mode);
        x = add(x, step);
    }
    if (font == fraction_font)
        x = ship_text_extended(ctx, 0x25, x, y, fraction_font, 0x80, mode);
    else
        y = add(y, 8);
    if (fraction_font) {
        ship_text_extended(ctx, tenths + 0x1a, x, y, fraction_font, color, mode);
        x = add(x, spacing(fraction_font));
        ship_text_extended(ctx, hundredths + 0x1a, x, y, fraction_font, color, mode);
    }
    return x;
}
