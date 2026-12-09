/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
int32_t ship_text_race_time(ShipTextRenderer *ctx, int32_t time, int32_t x, int32_t y, int32_t mode,
                            int32_t fraction_mode, int32_t link_mode)
{
    if (link_mode == 2) {
        if (mode < 6)
            mode += 14;
        if (fraction_mode >= 0 && fraction_mode < 6)
            fraction_mode += 14;
    }
    if (time < 0) {
        /* Retail draws the placeholder fraction in mode when mode is below 6. */
        int32_t code = mode < 6 ? 0x31 : 0x28, gap = mode < 6 ? 4 : 3;
        int32_t tail = mode < 6 ? mode : fraction_mode;
        x = ship_text_glyph(ctx, code, x, y, mode);
        x = ship_text_glyph(ctx, code, (int32_t)((uint32_t)x + (uint32_t)gap), y, mode);
        x = (int32_t)((uint32_t)ship_text_glyph(ctx, code, x, y, mode) + (uint32_t)gap);
        if (fraction_mode < 0)
            return (int32_t)((uint32_t)x - (uint32_t)gap);
        x = ship_text_glyph(ctx, code, x, y, tail);
        return ship_text_glyph(ctx, code, x, y, tail);
    }
    int32_t hundredths = time % 10, tenths = time / 10 % 10;
    int32_t seconds = time / 100 % 60, minutes = time / 100 / 60;
    x = ship_text_glyph(ctx, minutes % 10 + 0x1a, x, y, mode);
    x = ship_text_glyph(ctx, 0x24, x, y, mode);
    x = ship_text_glyph(ctx, seconds / 10 + 0x1a, x, y, mode);
    x = ship_text_glyph(ctx, seconds % 10 + 0x1a, x, y, mode);
    if (fraction_mode >= 0) {
        x = ship_text_glyph(ctx, 0x25, x, y, fraction_mode);
        x = ship_text_glyph(ctx, tenths + 0x1a, x, y, fraction_mode);
        x = ship_text_glyph(ctx, hundredths + 0x1a, x, y, fraction_mode);
    }
    return x;
}
