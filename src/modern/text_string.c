/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
int32_t ship_text_string(ShipTextRenderer *ctx, const uint8_t *text, int32_t x, int32_t y, int32_t mode,
                         int32_t link_mode, int32_t font_override)
{
    int32_t start = (int16_t)x, code = 0;
    if (link_mode == 2 && font_override && mode < 6)
        mode += 14;
    for (uint8_t c; (c = *text++);) {
        if (c == ' ') {
            x = (int32_t)((uint32_t)x + 8);
            continue;
        }
        code = ship_text_code(c, code, 0);
        x = ship_text_glyph(ctx, code, x, y, mode);
    }
    return (int32_t)((uint32_t)x - (uint32_t)start);
}
