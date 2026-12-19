#ifndef SHIP_GAME_SCREEN_OVERLAY_H
#define SHIP_GAME_SCREEN_OVERLAY_H

#include "renderer.h"

typedef struct {
    int32_t value, step, peaked;
} ShipScreenOverlay;

void ship_screen_dim_advance(ShipScreenOverlay *);
void ship_screen_fade_advance(ShipScreenOverlay *);

/* Draw the PAL sample. R also interpolates towards the next fade level. */
void ship_screen_dim(ShipRenderer *, int32_t value, int32_t dither);
void ship_screen_fade(ShipRenderer *, const ShipScreenOverlay *, int32_t next_value, int32_t dither);

#endif
