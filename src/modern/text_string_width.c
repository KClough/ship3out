/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
#include "ship_abort.h"
int16_t ship_text_string_width(const ShipTextRenderer *ctx, const uint8_t *text, int32_t mode,
                               int32_t link_mode, int32_t font_override)
{
    int32_t code = 0;
    uint16_t width = 0;
    if (link_mode == 2 && font_override && mode < 6)
        mode += 14;
    if (mode >= 20)
        abort();
    const Glyph *glyphs = ctx->fonts[mode < 6 ? 0 : mode < 12 ? 1 : mode < 14 ? 2 : 3];
    for (uint8_t c; (c = *text++);) {
        if (c == ' ') {
            width += 8;
            continue;
        }
        code = ship_text_code(c, code, 0);
        width += 2 + glyphs[code].width * 2;
    }
    return (int16_t)width;
}
