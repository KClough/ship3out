#ifndef SHIP_GAME_SCREEN_OVERLAY_H
#define SHIP_GAME_SCREEN_OVERLAY_H

#include "renderer.h"

typedef struct {
    int32_t value, step, peaked;
} ShipScreenOverlay;

void ship_screen_dim_advance(ShipScreenOverlay *);
void ship_screen_fade_advance(ShipScreenOverlay *);

/* 8012b71c: value > 0 submits a semi-transparent grey-8 fullscreen quad,
 * bracketed by blend-0 and blend-1 draw modes at OT[0]. Then value += step
 * with word wrapping, clamped to 0..32; step and peaked survive. */
void ship_screen_dim(ShipRenderer *, ShipScreenOverlay *, int32_t dither);
/* 8012b824: value < 0 is inactive. Otherwise submit the grey value (low byte
 * when step > 0, upper-clamped to 255 otherwise), bracketed by blend-2 and
 * blend-1 modes at OT[0]. Wrapped value += step: >=256 clamps to 255, flips
 * step and sets peaked=1; <0 clamps to -1 and flips step. */
void ship_screen_fade(ShipRenderer *, ShipScreenOverlay *, int32_t dither);

#endif
