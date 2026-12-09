/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "resource_runtime.h"
#include "pal.h"
#include <libapi.h>
#include <libetc.h>

static void resource_enter(ShipResourceRuntime *runtime)
{
    if (!ship_psyz_interrupts_enabled()) ++runtime->critical_depth;
    else { runtime->critical_depth = 0; SwEnterCriticalSection(); }
}
static void resource_leave(ShipResourceRuntime *runtime)
{
    if (runtime->critical_depth) --runtime->critical_depth;
    else SwExitCriticalSection();
}
static void resource_frame_reset(ShipResourceRuntime *runtime)
{
    for (;;) {
        resource_enter(runtime);
        runtime->frame_busy = runtime->live_frame_busy ? *runtime->live_frame_busy : runtime->frame_busy;
        bool ready = runtime->frame_busy == 0;
        resource_leave(runtime);
        if (ready) break;
        VSync(0);
    }
    runtime->frame_advance = 0;
    runtime->frame_stopped = 1;
    runtime->frame_mode = 2;
    runtime->frame_busy = 0;
    if (runtime->publish) runtime->publish(runtime);
    for (s32 i = 0; i < runtime->view_count; ++i) {
        runtime->view_status[i] = 0;
        ClearOTagR(runtime->ordering_tables[i], 0x432);
    }
    runtime->display_buffer = 0;
    runtime->display_ready = 1;
    runtime->draw_buffer = 0;
    if (runtime->publish) runtime->publish(runtime);
}
void ship_resources_begin(ShipResourceRuntime *runtime, ShipDisplay *display,
                          void (*callback)(void))
{
    resource_frame_reset(runtime);
    resource_enter(runtime);
    runtime->resume_mode = runtime->frame_mode;
    runtime->frame_mode = 1;
    if (runtime->publish) runtime->publish(runtime);
    resource_leave(runtime);
    ship_display_dither(display, 0);
    runtime->phase = 0;
    if (runtime->loading == 0) {
        runtime->loading = 1;
        resource_enter(runtime);
        runtime->callback = callback;
        if (runtime->publish) runtime->publish(runtime);
        resource_leave(runtime);
    } else if (runtime->publish) runtime->publish(runtime);
}
void ship_resources_finish(ShipResourceRuntime *runtime)
{
    if (runtime->loading != 1) return;
    runtime->loading = 0;
    resource_enter(runtime);
    runtime->callback = NULL;
    if (runtime->publish) runtime->publish(runtime);
    resource_leave(runtime);
    resource_frame_reset(runtime);
    resource_enter(runtime);
    runtime->frame_mode = runtime->resume_mode;
    if (runtime->publish) runtime->publish(runtime);
    resource_leave(runtime);
}
