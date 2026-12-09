/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
int32_t ship_text_signed(ShipTextRenderer *ctx, int32_t value, int32_t x, int32_t y, int32_t mode,
                         int32_t width, int32_t link_mode)
{
    if (link_mode == 2 && mode < 6)
        mode += 14;
    if (value < 0) {
        value = (int32_t)(0u - (uint32_t)value);
        x = ship_text_glyph(ctx, 0x28, x, y, mode);
    }
    return ship_text_integer(ctx, value, x, y, mode, width);
}
