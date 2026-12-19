#ifndef SHIP_GAME_FRAME_PRESENT_H
#define SHIP_GAME_FRAME_PRESENT_H
#include <stddef.h>
#include "frame.h"
#include "display.h"
#include "racer.h"
#include "sound_state.h"
#include "countdown_state.h"

typedef struct {
    ShipFrame *frame;
    ShipDisplay *display;
    Racer *racers;
    size_t racer_count;
    ShipSoundState *sound;
    const CountdownState *countdown;
    uint16_t page;
} ShipFramePresentation;

/* 800eea44: -1 submits the background; other indices select a backed racer. */
void ship_frame_draw(ShipFramePresentation *presentation, int32_t index);
/* PAL device work, independent of whether a picture follows. */
void ship_frame_audio(ShipSoundState *, const CountdownState *);
void ship_frame_flip(ShipFramePresentation *, const int32_t *loading);
/* 800ee9cc: sound update, page flip, display barrier, then a nonloading wait. */
void ship_frame_present(ShipFramePresentation *presentation, const int32_t *loading);
#endif
