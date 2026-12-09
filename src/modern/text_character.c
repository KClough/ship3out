/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
int32_t ship_text_character(ShipTextRenderer *ctx, uint8_t c, int32_t x, int32_t y, int32_t mode)
{
    int32_t start = (int16_t)x;
    if (c == ' ')
        x = (int32_t)((uint32_t)x + 8);
    else if (c)
        x = ship_text_glyph(ctx, ship_text_code(c, 0, 1), x, y, mode);
    return (int32_t)((uint32_t)x - (uint32_t)start);
}
