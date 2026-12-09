/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "text.h"
#include "asset.h"
#include "ship_abort.h"
int32_t ship_text_extended_button(ShipExtendedTextRenderer *ctx, const uint8_t *widths,
                                  const uint8_t *text, int32_t x, int32_t y, int32_t button,
                                  int32_t color, int32_t shade)
{
    const int64_t code = (int64_t)button + (button < 4 ? 0x44 : 0x4c);
    if (code < 0 || code >= 100 || color < 6 || color > 9)
        abort(); /* outside the 100-glyph side table and its width span */
    /* Retail arithmetic wraps. */
    const uint32_t start = (uint32_t)x - 1u;
    const uint32_t position = start + ship_asset_u16(widths + code * 2) % 100u - 1u;
    ship_text_extended(ctx, (int32_t)code, (int32_t)(start - 4u), y, 8, 0x81, color);
    const uint32_t advance =
        (uint32_t)ship_text_extended_string(ctx, text, (int32_t)position, y, 8, color, shade) + 6u;
    return (int32_t)(advance + position - start);
}
