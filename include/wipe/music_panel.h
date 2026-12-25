/* The bottom screen (3DS, RG DS Plus) shows the music. The game's thread fills this in ship_game_music_update; the host reads it
 * and leaves a request only between a field's answer and the next ask, while that thread waits. */
#ifndef WIPE_MUSIC_PANEL_H
#define WIPE_MUSIC_PANEL_H

#include <stdbool.h>
#include <stdint.h>

typedef struct { uint8_t width; uint32_t row[18]; } ShipPanelGlyph; /* bit 0: the left texel */

enum { SHIP_PANEL_NONE, SHIP_PANEL_PREV, SHIP_PANEL_MODE, SHIP_PANEL_NEXT };

typedef struct {
    bool fonts;                       /* the glyphs are there */
    ShipPanelGlyph font[64];          /* the menus' 18-line font, by glyph code */
    unsigned track, count;            /* from 1; 0: no music */
    unsigned seconds;
    bool repeat;
    char title[64], artist[64];
    int request;                      /* SHIP_PANEL_*, taken by the game */
} ShipMusicPanel;
extern ShipMusicPanel ship_music_panel;

#endif
