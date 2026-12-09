#ifndef SHIP_MODERN_RESOURCE_RUNTIME_H
#define SHIP_MODERN_RESOURCE_RUNTIME_H
#include "resources.h"
#include <libgpu.h>
#include "display.h"

/* Native owner of 8014ba40/8014baa0 and their frame/display closure. Callback
 * is the actual handler installed by 801208ec, not a sound-enabled scalar.
 * Ordering tables and status arrays belong to the display owner, not a
 * guest-memory mirror. */
typedef struct ShipResourceRuntime ShipResourceRuntime;
struct ShipResourceRuntime {
    s32 loading, resume_mode;
    void (*callback)(void);
    s16 phase;
    s32 frame_busy, frame_advance, frame_stopped, frame_mode;
    s32 view_count;
    u8 *view_status;
    OT_TYPE **ordering_tables;
    s16 display_buffer;
    s32 display_ready, draw_buffer;
    u32 critical_depth;
    /* ISR-owned frame activity may change during VSync. A platform that splits
     * these owners supplies the live word and publishes scalar transitions
     * before interrupts/waits; ordinary native owners need neither hook. */
    volatile s32 *live_frame_busy;
    void (*publish)(const ShipResourceRuntime *);
};

/* 8014ba40 resets the live frame even on repeated entry. The supplied callback
 * is the platform's real loading handler; it is installed only from loading=0. */
void ship_resources_begin(ShipResourceRuntime *runtime, ShipDisplay *display,
                          void (*callback)(void));
void ship_resources_finish(ShipResourceRuntime *runtime);
#endif
