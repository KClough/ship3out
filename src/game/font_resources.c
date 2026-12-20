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
void ship_font_bank_decode(ShipFontResources *fonts, ShipTextureStore *textures,
                           ShipTextureBatch *batch, const void *bank)
{
    s16 base = textures->count;
    ship_texture_unpack(batch, bank); ship_texture_publish(textures, batch);
    if (!fonts) return; /* Index-only startup needs no glyph or renderer state. */
    fonts->texture_end = textures->count;
    fonts->texture_801ce990 = (s16)(base + 5);
    fonts->texture_801cda38 = (s16)(base + 20); fonts->texture_801cda34 = (s16)(base + 21);
}

void ship_font_resources_load(ShipFontResources *fonts, ShipTextureStore *textures,
                               ShipTextureBatch *batch, const void *bank,
                               POLY_FT4 packets[SHIP_TEXT_PACKETS], ShipOrderingTag *head)
{
    s16 base = textures->count;
    ship_font_bank_decode(fonts, textures, batch, bank);
    fonts->renderer = (ShipExtendedTextRenderer){
        .base = {.fonts = {fonts->layouts.font18,fonts->layouts.font8,fonts->layouts.side9,fonts->layouts.font16},
            .textures = (const QuadTextureResource *const *)textures->textures, .texture_base = base,
            .next = packets, .head = head}, .font8_side = fonts->layouts.side8, .font8_special = fonts->layouts.special8,
        .font18_textures = {base+4,base+1,base+2,base+3},
        .font8_textures = {base+11,base+6,base+7,base+8,base+9,base+10},
        .side8_textures = {base+12,base+13}, .side9_textures = {base+25,base+26},
        .font16_textures = {base+17,base+14,base+15,base+16}};
    for (unsigned i = 0; i < SHIP_TEXT_PACKETS; ++i) {
        SetPolyFT4(&packets[i]); packets[i].tpage = 0x19; packets[i].code = 0x2d;
        packets[i].r0 = packets[i].g0 = packets[i].b0 = 255; SetSemiTrans(&packets[i], 0);
    }
    ship_font_configure(&fonts->layouts,8,0); ship_font_configure(&fonts->layouts,8,2);
    ship_font_configure(&fonts->layouts,18,0); ship_font_configure(&fonts->layouts,8,1);
    ship_font_configure(&fonts->layouts,9,1); ship_font_configure(&fonts->layouts,16,0);
}
