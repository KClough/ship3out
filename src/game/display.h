#ifndef SHIP_GAME_DISPLAY_H
#define SHIP_GAME_DISPLAY_H
#include "renderer.h"
typedef struct {
    DISPENV display[2];
    DRAWENV overlay[2],background[2],strips_and_tiles[12],quadrants[4];
    /* Retail 8018ae88/801a4b60: one per frame buffer, three in split-screen
     * (800ee338(3)). */
    ShipOrderingTag *ot[3];
    u8 *packets[3]; size_t packet_capacity;
    s32 dither_enabled,dither_bits;
} ShipDisplay;
/* COP2 arithmetic state, independent of display buffers and video mode. */
void ship_geometry_init(void);
/* Caller owns 1074 native OT tags and at least 81920 packet bytes per buffer.
 * SDK DRAWENV already owns its DR_ENV: do not append a second packet. */
void ship_display_init(ShipDisplay *display);
void ship_display_dither(ShipDisplay *display,s32 enabled);
#endif
