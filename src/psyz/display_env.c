/* SCES_028.45 PutDispEnv (8015d74c), not the different SDK revision shipped
 * by upstream PSY-Z. Original tables are imported into gpu_footer_data.c.
 * Recovered source: ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74;
 * see src/game/UPSTREAM_NOTICE. */
#include "libgpu_private.h"
#include "gpu_packets.h"
#include "psyz_memory.h"
#include "pal.h"
#include <libetc.h>
#include <psyz/gpu.h>
#include <string.h>

#define CLAMP(value, low, high) ((value) < (low) ? (low) : ((value) > (high) ? (high) : (value)))

static uint32_t display_puts;

bool ship_psyz_display_memory(ShipPsyzVisit visit, void *ctx)
{
    return visit(ctx, &display_puts, sizeof display_puts) &&
           visit(ctx, &Psyz_GpuFront, sizeof Psyz_GpuFront);
}

uint32_t ship_psyz_display_puts(void)
{
    return display_puts;
}

DISPENV *PutDispEnv(DISPENV *env)
{
    GpuFrontState *state = &Psyz_GpuFront;
    DISPENV *cached = &state->disp;
    int resolution;
    if (env->disp.w <= 280) resolution = 0;
    else if (env->disp.w <= 352) resolution = 1;
    else if (env->disp.w <= 400) resolution = 2;
    else if (env->disp.w <= 560) resolution = 3;
    else resolution = 4;
    if (state->level >= 2) GPU_printf("PutDispEnv(%p)...\n", (void*)env);
    Psyz_GpuDisplayCommand(0x05000000u | (env->disp.x & 0x3ff) |
                          ((env->disp.y & 0x3ff) << 10));
    if (memcmp(&cached->isinter, &env->isinter, 4) ||
        memcmp(&cached->disp, &env->disp, sizeof env->disp)) {
        static const unsigned mode_bits[5] = {0, 1, 0x40, 2, 3};
        env->pad0 = (u_char)GetVideoMode();
        unsigned mode = 0x08000000u | mode_bits[resolution];
        if (env->pad0 == MODE_PAL) mode |= 8;
        if (env->isrgb24) mode |= 0x10;
        if (env->isinter) mode |= 0x20;
        if (state->reverse) mode |= 0x80;
        if (env->disp.h > (env->pad0 ? 288 : 256)) mode |= 0x24;
        Psyz_GpuDisplayCommand(mode);
        env->pad0 = 8; /* Retail forces range recalculation after a mode change. */
    }
    if (memcmp(&cached->screen, &env->screen, sizeof env->screen) || env->pad0 == 8) {
        env->pad0 = (u_char)GetVideoMode();
        const uint16_t *range = gpu_horizontal_ranges[env->pad0][resolution];
        int dots = gpu_dot_clock_multipliers[resolution];
        int h_start = range[0] + env->screen.x * dots;
        int span = range[1] - range[0];
        if (env->screen.w) span = (span * env->screen.w) >> 8;
        int h_end = h_start + span;
        int v_start = env->screen.y + (env->pad0 ? 19 : 16);
        int v_end = v_start + (env->screen.h ? env->screen.h : 240);
        if (env->pad0) {
            h_start = CLAMP(h_start, 540, 3220);
            h_end = CLAMP(h_end, h_start + dots * 4, 3260);
            v_start = CLAMP(v_start, 19, 303);
            v_end = CLAMP(v_end, v_start + 2, 305);
        } else {
            h_start = CLAMP(h_start, 500, 3250);
            h_end = CLAMP(h_end, h_start + dots * 4, 3290);
            v_start = CLAMP(v_start, 16, 257);
            v_end = CLAMP(v_end, v_start + 2, 258);
        }
        Psyz_GpuDisplayCommand(0x06000000u | (h_start & 0xfff) | ((h_end & 0xfff) << 12));
        Psyz_GpuDisplayCommand(0x07000000u | (v_start & 0x3ff) | ((v_end & 0x3ff) << 10));
    }
    memcpy(cached, env, sizeof *env);
    ++display_puts;
    return env;
}
