#ifndef SHIP_GAME_TEXT_H
#define SHIP_GAME_TEXT_H

#include "renderer.h"
#include "glyph.h"
#include "quad_texture.h"
#include "cyrillic.h"
#ifdef SHIP_PSX
#include "psx_fonts.h"
#endif

typedef struct {
    const Glyph *fonts[4]; /* 18-, 8-, 9- and 16-pixel fonts. */
    const QuadTextureResource *const *textures;
    int32_t texture_base;
    bool hud_scene_only; /* HUD glyphs record overlays without touching next or head. */
    POLY_FT4 *next;
    ShipOrderingTag *head;
} ShipTextRenderer;

/* Shared by the basic and extended fonts. Atlas rows can differ from the
 * displayed height (the compact pause face). */
typedef struct {
    uint16_t tpage, clut;
    bool semi;
} ShipTextMaterial;
void ship_text_scene_glyph(const Glyph *, int rows, int x, int y, int width, int height,
                           ShipTextMaterial, unsigned space, CVECTOR color);

/* Retail 80105354: always semi-transparent, with the supplied gray level. */
int32_t ship_text_semi(ShipTextRenderer *, int32_t code, int32_t x, int32_t y, int32_t mode, int32_t color);

/* Retail 80105cdc. Mode selects a font/texture (game modes are below 20);
 * code and texture_base + mode - 1 index the supplied tables. Inserts after
 * head, retaining its payload/length and the previous successor. */
int32_t ship_text_glyph(ShipTextRenderer *ctx, int32_t code, int32_t x,
                        int32_t y, int32_t mode);

/* HUD values fit five decimal digits; widths fit the twelve-slot digit buffer.
 * A sixth digit would draw an unwritten retail stack slot and a width above
 * 12 would overrun it: both abort. */
int32_t ship_text_integer(ShipTextRenderer *, int32_t value, int32_t x, int32_t y, int32_t mode, int32_t width);
void ship_text_number(ShipTextRenderer *, int32_t value, int32_t fraction, int32_t x, int32_t y, int32_t mode, int32_t width);
void ship_text_hud_digits(const ShipTextRenderer *, uint8_t source, uint8_t format,
                         uint32_t value, int32_t x, int32_t y, int32_t mode);
void ship_text_hud_end(void);

/* Retail character map shared by 80105b78, 8010f248 and 80110094: punctuation
 * codes 0x24..0x32, letters from 0 and digits from 0x1a. Other characters
 * below '0' keep the previous code; only 80110094 maps '#' and '^'. */
static inline int32_t ship_text_code(uint8_t c, int32_t previous, int hash_caret)
{
#ifdef SHIP_PSX
    if (c >= 128 && psx_fonts.display[c-128] != 0xff) return psx_fonts.display[c-128];
#else
    int letter = ship_russian_letter(c);
    if (letter >= 0) return SHIP_RU_FIRST + letter % SHIP_RU_LETTERS;
#endif
    switch (c) {
    case ':': return 0x24;
    case '.': return 0x25;
    case '/': return 0x26;
    case '+': return 0x27;
    case '-': return 0x28;
    case '%': return 0x29;
    case '#': if (hash_caret) return 0x2a; break;
    case '^': if (hash_caret) return 0x2b; break;
    case '[': return 0x2e;
    case ']': return 0x2f;
    case '_': return 0x30;
    case '=': return 0x31;
    case '?': return 0x32;
    }
    if (c >= 'A') return c - 'A';
    if (c >= '0') return c - 0x16;
    return previous;
}

/* Retail 80105b78: draws a NUL-terminated string (space advances 8) and
 * returns the end x minus the 16-bit start x. Link mode 2 with the font
 * override selects modes 14..19 for modes below 6. */
int32_t ship_text_string(ShipTextRenderer *, const uint8_t *text, int32_t x, int32_t y, int32_t mode,
                         int32_t link_mode, int32_t font_override);
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
/* Cache the A-Z outlines for window labels, even before the first menu opens. */
void ship_text_menu_alphabet(const ShipTextRenderer *);
#endif
/* The stock 16-pixel pause font, resampled to ten pixels for dense settings. */
typedef enum { SHIP_PAUSE_TEXT_NORMAL, SHIP_PAUSE_TEXT_SELECTED, SHIP_PAUSE_TEXT_DISABLED } ShipPauseTextStyle;
void ship_text_pause_small(ShipTextRenderer *, const uint8_t *text, int32_t x, int32_t y, ShipPauseTextStyle style);

enum { SHIP_TEXT_SIDE_DISABLED = 0x303, SHIP_TEXT_SIDE_AMBER, SHIP_TEXT_SIDE_AMBER_DARK, SHIP_TEXT_SIDE_MUTED };
/* Frontend tab: dark 8-pixel display face at one screen pixel per texel. */
enum { SHIP_TEXT_TAB = 0x307 };
#ifndef SHIP_PSX
/* Host callers preconfigure raw or modulated packets. Preserve that bit in
 * GPU-ignored padding while a tinted side glyph overrides it. */
enum { SHIP_TEXT_TINT_MARK = 0x7470 };
#endif
/* Retail 8010f248: 16-bit width of a string as 80105b78 would draw it. Modes
 * of 20 or more select no font in retail (undefined), so native aborts. */
int16_t ship_text_string_width(const ShipTextRenderer *, const uint8_t *text, int32_t mode,
                               int32_t link_mode, int32_t font_override);
/* Retail 80110094: one character, the advance relative to the 16-bit start x. */
int32_t ship_text_character(ShipTextRenderer *, uint8_t c, int32_t x, int32_t y, int32_t mode);
/* Retail 80110560: '-' and the magnitude of a signed value through the
 * ship_text_integer digit rule (80105940); link mode 2 selects modes 14..19 for modes below 6. */
int32_t ship_text_signed(ShipTextRenderer *, int32_t value, int32_t x, int32_t y, int32_t mode,
                         int32_t width, int32_t link_mode);
/* Retail 80105558: race time in hundredths as M:SS (one minute digit) then
 * .TH in fraction_mode unless it is negative. Negative times draw '=' bars in
 * modes below 6, else '-'. Link mode 2 moves modes below 6 (fraction_mode
 * 0..5) to 14..19. */
int32_t ship_text_race_time(ShipTextRenderer *, int32_t time, int32_t x, int32_t y, int32_t mode,
                            int32_t fraction_mode, int32_t link_mode);

typedef struct {
    ShipTextRenderer base;
    const Glyph *font8_side, *font8_special;
    int16_t font18_textures[4]; /* Modes 0, 2, 3, 4; mode 1 uses base.texture_base. */
    int16_t font8_textures[6]; /* Modes 0..5; 0x200/0x201 use 1/5. */
    int16_t side8_textures[2], side9_textures[2]; /* Modes 6/7, 8/9. */
    int16_t font16_textures[4]; /* Fallback, 0/11/0x300, 10/0x302, 12/0x301. */
} ShipExtendedTextRenderer;

typedef struct {
    const char *label, *value;
    bool selected;
} ShipTextRow;

/* Fit binding rows, or a single pause label, to the given bounds. Rows draw
 * [first, first + window). With a scroll clock, long bindings scroll on
 * selection instead of shrinking the page's type. */
int ship_text_face_button(const char *label);
void ship_text_fit_rows(ShipTextRenderer *, ShipExtendedTextRenderer *, const ShipTextRow *rows, unsigned count,
                        const unsigned *scroll, unsigned first, unsigned window, int x, int y, int right, int bottom, bool frontend);
void ship_text_fit_pause_label(ShipTextRenderer *, const char *label, int x, int y, int right,
                              ShipPauseTextStyle);
void ship_text_pause_marquee(ShipTextRenderer *, const char *label, int x, int y, int right,
                             ShipPauseTextStyle, unsigned fields);
/* The pause font at any height: its width, or drawn shifted left by `offset` and clipped to [x, right];
 * `frontend` takes the front end's dark palette. */
int ship_text_pause_width(ShipTextRenderer *, const char *label, int height);
void ship_text_pause_clip(ShipTextRenderer *, const char *label, int x, int y, int right, int height,
                          ShipPauseTextStyle, bool frontend, int offset);

static inline int ship_text_marquee_offset(int limit, unsigned fields)
{
    if (limit <= 0 || fields <= 60) return 0;
    /* 36 px/sec at 50 Hz, with a 1.2-second dwell at each end. */
    const unsigned travel = (limit * 25 + 17) / 18;
    const unsigned phase = fields % (2 * (60 + travel));
    const unsigned leg = phase % (60 + travel);
    const int delta = leg <= 60 ? 0 : (leg - 60) * 18 / 25;
    return phase < 60 + travel ? delta : limit - delta;
}

/* Retail 8010eac4: host callers supply initialized packets. On PSX the
 * shared pool is reinitialized per glyph, raw except for side tints. Font 18
 * uses modes 0..4, font 8 uses 0..9, 0x200/0x201, 0x900/0x901, SHIP_TEXT_TAB, font 9
 * uses 6..9, and font 16 accepts any mode. Other font sizes return retail's
 * 6/18 selector residue without emitting or advancing a packet. */
int32_t ship_text_extended(ShipExtendedTextRenderer *ctx, int32_t code,
                           int32_t x, int32_t y, int32_t font,
                           int32_t color, int32_t mode);
/* For side glyphs: clip to [left, right), or only measure when both are equal. */
int32_t ship_text_side_clip(ShipExtendedTextRenderer *, int32_t code, int32_t x, int32_t y,
                           int32_t shade, int32_t mode, int32_t left, int32_t right);
/* Retail 8010f3cc: a string through ship_text_extended, returning the advance
 * from the 16-bit start x. COLOR is each glyph's mode and SHADE retail's
 * DAT_80173f9c. Spaces advance 12, 4 on tabs, or with font 8/9 and colors 6..9 (side
 * glyphs) 12 - font before uppercase letters, 5 before lowercase Cyrillic
 * and 2 otherwise. Side glyphs remap
 * letters, controls 4..7 and punctuation; their 41 accented bytes use the
 * font8_special glyphs in mode 0x900 (colors 6/7) or 0x901, which font 9
 * cannot draw (abort). Font 16 remaps controls 4..7 and punctuation.
 * Characters without a mapping repeat the previous code (0 at first). */
int32_t ship_text_extended_string(ShipExtendedTextRenderer *ctx, const uint8_t *text, int32_t x,
                                  int32_t y, int32_t font, int32_t color, int32_t shade);
/* The width of a string as ship_text_side_marquee draws it, in font 8. */
int32_t ship_text_side_width(ShipExtendedTextRenderer *, const uint8_t *, int32_t mode);
void ship_text_side_marquee(ShipExtendedTextRenderer *, const uint8_t *, int32_t x, int32_t right,
                            int32_t y, int32_t mode, int32_t shade, unsigned fields);
/* Retail 8010fe24: '-' (0x28, color 128) for a negative value, then the
 * digits as codes 0x1a.. in COLOR, zero-padded to WIDTH; MODE is each
 * glyph's mode. Retail returns nothing. As in ship_text_integer, a sixth
 * digit (an unwritten stack slot) or a width above 12 aborts; INT32_MIN
 * stays negative after negation and so reaches the sixth digit. */
void ship_text_extended_integer(ShipExtendedTextRenderer *ctx, int32_t value, int32_t x, int32_t y,
                                int32_t font, int32_t width, int32_t color, int32_t mode);
/* Retail 8010f988: a time in hundredths as MM:SS (FLAGS bit 0: one minute
 * digit; bit 1: no minutes or ':'), then tenths and hundredths in
 * FRACTION_FONT. Digits use COLOR and advance by the font's fixed spacing
 * (26 for font 18, 22 for 16, else 12), ignoring glyph advances; ':' and '.'
 * use color 128 and their own advance. '.' is drawn only when both fonts
 * match; otherwise the fraction drops 8 rows. Fraction font 0 omits the
 * fraction. Negative times draw five '-' (0x28, color 128), a 4-pixel gap
 * before the second and fourth. Returns the final x. Retail's unused sixth
 * argument is dropped. */
int32_t ship_text_extended_time(ShipExtendedTextRenderer *ctx, int32_t time, int32_t x, int32_t y,
                                int32_t font, int32_t fraction_font, uint8_t flags, int32_t color,
                                int32_t mode);
/* Retail 8010ffa0: controller button glyph 0x44 + BUTTON (buttons below 4)
 * or 0x4c + BUTTON in font 8, color 0x81 at x - 5, then TEXT through
 * ship_text_extended_string at x - 2 + the glyph's width entry % 100. COLOR
 * is the glyph and string mode and SHADE the string shade. Returns the string
 * advance + 5 + that width, i.e. relative to x - 1 plus 6. WIDTHS is the
 * little-endian font-8 mode-1 width span (80173de8, 100 entries as in
 * ShipFontLayouts). Only side colors 6..9 read the 100-glyph table that holds
 * button codes; other colors, or codes outside the span, abort. */
int32_t ship_text_extended_button(ShipExtendedTextRenderer *ctx, const uint8_t *widths,
                                  const uint8_t *text, int32_t x, int32_t y, int32_t button,
                                  int32_t color, int32_t shade);

#endif
