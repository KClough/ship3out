#ifndef SHIP_GAME_TEXT_RESOURCES_H
#define SHIP_GAME_TEXT_RESOURCES_H
#include "resources.h"
#include "text.h"
#include "texture_store.h"

/* Six bounded asset spans: German, French, English, Italian, Spanish, then
 * the legacy alternate span including its retail-consumed following bytes.
 * Only the first five are normalized by selection. All spans must be supplied
 * before first selection; they remain mutable for explicit normalization.
 * The 347th pointer is retail's final write cursor, not an invented string.
 * Native capacity includes the alternate's exact output, not its heap overflow. */
typedef struct {
    u8 *tables[6];
    size_t table_bytes[6];
    u8 *buffer, *strings[347];
    u32 capacity, written;
} ShipLanguageResources;

u32 ship_language_normalize(ShipLanguageResources *resources, u32 language);
void ship_language_select(ShipLanguageResources *resources, u32 language);

typedef struct {
    /* LE width spans for 18, 8, 8-mode1, 9-mode1, 16 and 8-mode2. Read the
     * original contiguous spans (64 or 100 entries), not C array extents:
     * some retail readers intentionally reach into the neighbouring table. */
    const u8 *widths[6];
#ifndef SHIP_PSX
    Glyph font18[SHIP_RU_FIRST + SHIP_RU_LETTERS], font8[SHIP_RU_FIRST + SHIP_RU_LETTERS];
    Glyph side8[SHIP_RU_SIDE + 2 * SHIP_RU_LETTERS], side9[SHIP_RU_SIDE + 2 * SHIP_RU_LETTERS];
    Glyph font16[SHIP_RU_FIRST + SHIP_RU_LETTERS], special8[64];
#endif
} ShipFontLayouts;

#ifndef SHIP_PSX
void ship_font_configure(ShipFontLayouts *fonts, s32 font, s32 mode);
#endif

/* Font-resource portion of 80104ac4: actual packed font TIM bank, texture
 * selectors, a page of initialized FT4 packets per buffer and the six configured layouts.
 * Loading/frame scheduling and HUD remain explicit calls owned by the front
 * end, not hidden side effects of glyph decoding. Renderer head is supplied
 * by the native display owner. */
typedef struct {
    ShipFontLayouts layouts;
    ShipExtendedTextRenderer renderer;
    s16 texture_end;
    s16 texture_801ce990, texture_801cda38, texture_801cda34;
#ifndef SHIP_PSX
    bool cyrillic; /* Native language menu or a saved Russian selection. */
#endif
} ShipFontResources;
void ship_font_bank_decode(ShipFontResources *fonts, ShipTextureStore *textures,
                           ShipTextureBatch *batch, const void *bank);
void ship_font_resources_load(ShipFontResources *fonts, ShipTextureStore *textures,
                               ShipTextureBatch *batch, const void *bank,
                               POLY_FT4 packets[SHIP_TEXT_PACKETS], ShipOrderingTag *head);
#endif
