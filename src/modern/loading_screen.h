#ifndef SHIP_MODERN_LOADING_SCREEN_H
#define SHIP_MODERN_LOADING_SCREEN_H
#include "resource_runtime.h"
#include "frame_present.h"
#include "text.h"

typedef struct {
    ShipResourceRuntime *resources;
    ShipFramePresentation *presentation;
    ShipTextRenderer *text;
    const uint8_t *label;
    uint8_t active;
    int32_t link_mode, font_override;
} ShipLoadingScreen;

/* The SDK callback has no userdata; binding follows ship_frame_bind's
 * single-machine-thread ownership and returns the prior owner for restoration.
 * All referenced frame, display, text, sound and resource owners must outlive
 * the installed callback. */
ShipLoadingScreen *ship_loading_bind(ShipLoadingScreen *screen);
/* 8014b6fc: real frame/text/sound submission at phases 0/24, wrap at 48.
 * A nonzero active guard rejects recursive callbacks without touching state. */
void ship_loading_screen(void);
/* Optional instant-load handoff: finish a pending second page before removing
 * the callback, using real submission rather than waiting for phase 24. */
void ship_loading_finish_pair(ShipLoadingScreen *screen);
#endif
