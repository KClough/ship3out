#ifndef SHIP_GAME_HUD_CANVAS_H
#define SHIP_GAME_HUD_CANVAS_H

#include "hud_widgets.h"
#include "scene_record.h"

/* Immediate submission in authored order. Widgets select artwork and layout;
 * only the canvas interprets the original texture resources and packet pools. */
typedef const QuadTextureResource HudImage;
enum {
    HUD_OPAQUE = 0, HUD_HALF = 1, HUD_ADD = 2,
    HUD_SWATCH = 4,       /* stretch the first texel */
    HUD_BOTTOM_UP = 8,    /* reverse both source and destination rows */
    HUD_SPLIT_BORDER = 16, HUD_CLOCK_WINDOWS = 32, HUD_PICKUP = 64,
    HUD_BACKING_ONLY = 128, /* retail includes the plate even without an arrow */
};
enum { HUD_MIRROR = 1, HUD_TURN = 2, HUD_TURN_BACK = 4 };

typedef struct {
    HudImage *image;
    int16_t x, y, width, height;
    uint8_t shade;
    bool pulse;
    uint8_t next_shade;
    HudImage *next_image;
    uint8_t age, span;
} HudStatusIcon;

void hud_sprite(ShipHudWidgets *, HudImage *, int x, int y, int width, int height, unsigned style);
void hud_gauge(ShipHudWidgets *, HudImage *, int x, int y, int length, int height, int fill, unsigned index);
void hud_status(ShipHudWidgets *, const HudStatusIcon *);
void hud_direction(ShipHudWidgets *, HudImage *, int x, int y, unsigned transform, bool rival, bool lit, bool show);
void hud_solid(ShipRenderer *, const int16_t xy[4][2], uint8_t r, uint8_t g, uint8_t b);
void hud_dot(ShipHudWidgets *, unsigned row, uint8_t r, uint8_t g, uint8_t b);
void hud_blend(ShipHudWidgets *, unsigned style);
ShipTextRenderer *hud_text_begin(ShipHudWidgets *);
void hud_digits(ShipHudWidgets *, unsigned source, unsigned format, int value, int x, int y, int font);
void hud_text_end(ShipHudWidgets *);
void hud_label(ShipHudWidgets *, const uint8_t *, int x, int y, int font);
void hud_demo_label(ShipHudWidgets *, ShipExtendedTextRenderer *, int shade);

#endif
