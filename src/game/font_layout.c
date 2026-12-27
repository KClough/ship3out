/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "text_resources.h"
#include "asset.h"
#include "ship_abort.h"
void ship_font_configure(ShipFontLayouts *fonts, s32 font, s32 mode)
{
    font &= 255; mode &= 255;
    const u8 *widths; Glyph *destination; s32 count = 64, dy = 0, dx = 0;
    switch (font) {
    case 8:
        if (mode == 1) { widths = fonts->widths[2]; destination = fonts->side9; count = 100; font = 9; dy = 158; dx = 1; }
        else if (mode == 2) { widths = fonts->widths[5]; destination = fonts->special8; dy = 204; dx = 1; }
        else { widths = fonts->widths[1]; destination = fonts->font8; dy = 61; }
        break;
    case 9:
        if (mode != 1) abort(); /* Other 9 modes have no retail width-table selection. */
        widths = fonts->widths[3]; destination = fonts->side8; count = 100; font = 8; dy = 70; dx = 1;
        break;
    case 18: widths = fonts->widths[0]; destination = fonts->font18; dy = 5; break;
    case 16: widths = fonts->widths[4]; destination = fonts->font16; dy = 102; break;
    default: abort();
    }
    for (s32 i = 0; i < count; ++i) {
        s16 value = (s16)ship_asset_u16(widths + i * 2);
        s16 line = value / 100, row = line * font, x = 0;
        for (s32 j = 0; j < i; ++j) {
            s16 other = (s16)ship_asset_u16(widths + j * 2);
            if (other / 100 == line)
                x = (s16)(x + other % 100 + (font >= 10 || mode == 0));
        }
        destination[i] = (Glyph){(s16)(x + dx), (s16)(row + dy), (s16)(value % 100 - dx)};
    }
}
