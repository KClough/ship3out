/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "text_resources.h"
#if !defined(SHIP_PSX) && !defined(SHIP_NO_DISPLAY)
#include "font_cyrillic.h"
#endif
void ship_font_bank_decode(ShipFontResources *fonts, ShipTextureStore *textures,
                           ShipTextureBatch *batch, const void *bank)
{
    s16 base = textures->count;
    ship_texture_unpack(batch, bank);
#if !defined(SHIP_PSX) && !defined(SHIP_NO_DISPLAY)
    if (fonts && fonts->cyrillic) ship_font_cyrillic(&fonts->layouts, batch);
#endif
    ship_texture_publish(textures, batch);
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
#ifdef SHIP_PSX
    /* Retain pointers into the fixed CD load window, not copies of its
     * current glyphs: language selection replaces the layout in place. */
    const PsxFonts *layout = &psx_fonts;
#else
    const ShipFontLayouts *layout = &fonts->layouts;
    ship_font_configure(&fonts->layouts,8,0); ship_font_configure(&fonts->layouts,8,2);
    ship_font_configure(&fonts->layouts,18,0); ship_font_configure(&fonts->layouts,8,1);
    ship_font_configure(&fonts->layouts,9,1); ship_font_configure(&fonts->layouts,16,0);
#endif
    ship_font_bank_decode(fonts, textures, batch, bank);
    fonts->renderer = (ShipExtendedTextRenderer){
        .base = {.fonts = {layout->font18,layout->font8,layout->side9,layout->font16},
            .textures = (const QuadTextureResource *const *)textures->textures, .texture_base = base,
            .next = packets, .head = head}, .font8_side = layout->side8, .font8_special = layout->special8,
        .font18_textures = {base+4,base+1,base+2,base+3},
        .font8_textures = {base+11,base+6,base+7,base+8,base+9,base+10},
        .side8_textures = {base+12,base+13}, .side9_textures = {base+25,base+26},
        .font16_textures = {base+17,base+14,base+15,base+16}};
#ifndef SHIP_PSX
    for (unsigned i = 0; i < SHIP_TEXT_PACKETS; ++i) {
        SetPolyFT4(&packets[i]); packets[i].tpage = 0x19; packets[i].code = 0x2d;
        packets[i].r0 = packets[i].g0 = packets[i].b0 = 255; SetSemiTrans(&packets[i], 0);
    }
#endif
}
