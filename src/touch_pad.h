#ifndef SHIP_TOUCH_PAD_H
#define SHIP_TOUCH_PAD_H

#include <SDL3/SDL.h>
#include "wipe/link.h"

enum { TOUCH_CONTROLS = 11, TOUCH_FINGERS = 12, TOUCH_TIME_KEYS = 9 };

typedef struct {
    SDL_FPoint center;
    float radius;
    uint16_t button;
    unsigned icon;
} TouchControl;

typedef struct {
    SDL_TouchID device;
    SDL_FingerID id;
    SDL_FPoint down, at;
    uint64_t since;
    const TouchControl *control;
    const TouchControl *extra; /* fire or boost, while the throttle finger is over it */
    uint32_t time_keys;        /* host hotkeys, never virtual controller buttons */
    uint16_t slid;             /* every button this finger slid onto, to undo on cancel */
    bool active, tap, slide;   /* slide: started on the throttle */
} TouchFinger;

typedef struct {
    TouchControl controls[TOUCH_CONTROLS];
    SDL_FRect time_keys[TOUCH_TIME_KEYS];
    bool time_open, time_folded;
    /* Foldables only: unfolded, near-square screen in a race -> any touch off a control is L2 (left half) or R2 (right half). */
    TouchControl zones[2];
    bool brake_zones;
    TouchFinger fingers[TOUCH_FINGERS];
    SDL_Rect safe;
    SDL_FPoint tap_at;
    uint64_t tap_since;
    int width, height;
    float scale, display_scale;
    float left_gap_px; /* From the window edge; zero uses the scaled layout. */
    unsigned count, taps;
    uint16_t pressed;
    TouchOverlay policy;
    bool configured, menu, digital, visible, used_physical;
} TouchPad;

typedef struct {
    uint16_t buttons;
    uint32_t axes;
    bool steering;
} TouchSample;

/* The device has a hinge; without one the brake zones stay off. */
void touch_pad_set_foldable(bool foldable);
void touch_pad_configure(TouchPad *pad, int width, int height, SDL_Rect safe, float display_scale,
                         bool menu, bool digital, TouchOverlay policy);
void touch_pad_physical_event(TouchPad *pad, const SDL_Event *event);
void touch_pad_cancel(TouchPad *pad);
bool touch_pad_over_control(const TouchPad *pad, const SDL_TouchFingerEvent *event);
void touch_pad_event(TouchPad *pad, const SDL_TouchFingerEvent *event);
/* Held LINK_HOTKEY_* bits, sampled independently of simulation advances. */
uint32_t touch_pad_time(const TouchPad *pad);
TouchSample touch_pad_sample(TouchPad *pad);
void touch_pad_draw(const TouchPad *pad, SDL_Renderer *renderer);

#endif
