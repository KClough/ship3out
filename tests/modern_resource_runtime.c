/* Retail resource completion, real nested critical sections and SDK OTs. */
#define _POSIX_C_SOURCE 200809L
#include "resource_runtime.h"
#include "pal.h"
#include <libapi.h>
#include <libetc.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define TAGS 0x432
static bool waiting_begin, observed_begin_wait;
static s32 waiting_loading;
static ShipResourceRuntime runtime;
static OT_TYPE *tables[2];
static u8 statuses[2];
static ShipDisplay *display;
static void on_field(void)
{
    if (waiting_begin && runtime.frame_busy) {
        assert(runtime.loading == waiting_loading && runtime.callback == on_field);
        assert(runtime.phase == 37 && runtime.frame_mode == 10);
        observed_begin_wait = true;
    }
    runtime.frame_busy = 0;
}
static void loading_callback(void) { ++runtime.phase; }
static s32 callback_identity(void (*callback)(void))
{
    if (!callback) return 0;
    if (callback == on_field) return 7;
    assert(callback == loading_callback);
    return 8;
}
static void initialize(void)
{
    display = calloc(1, sizeof *display); assert(display);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)display > UINT32_MAX);
#endif
    for (unsigned i = 0; i < 2; ++i) {
        tables[i] = malloc(TAGS * sizeof *tables[i]); assert(tables[i]);
#if UINTPTR_MAX > UINT32_MAX
        assert((uintptr_t)tables[i] > UINT32_MAX);
#endif
    }
}
static void prepare(s32 loading, unsigned busy, unsigned views, s32 mode, unsigned masked)
{
    ship_psyz_clock_reset(); ship_psyz_advance_to(0); ResetGraph(0);
    runtime = (ShipResourceRuntime){.loading = loading, .resume_mode = mode, .callback = on_field, .phase = 37,
        .frame_busy = (s32)busy, .frame_advance = 8, .frame_stopped = 9, .frame_mode = 10,
        .view_count = (s32)views, .view_status = statuses, .ordering_tables = tables,
        .display_buffer = 1, .display_ready = 11, .draw_buffer = 12, .critical_depth = masked ? 3 : 0};
    statuses[0] = 21; statuses[1] = 22;
    VSyncCallback(on_field);
    if (masked) EnterCriticalSection();
    for (unsigned v = 0; v < 2; ++v)
        for (unsigned i = 0; i < TAGS; ++i) {
            setaddr(tables[v] + i, tables[v] + (i ? i - 1 : TAGS - 1)); setlen(tables[v] + i, 7);
        }
}
static void scenario(FILE *out, s32 loading, unsigned busy, unsigned views, s32 mode, unsigned masked)
{
    prepare(loading, busy, views, mode, masked);
    ship_resources_finish(&runtime);
    s32 state[] = {runtime.loading, runtime.resume_mode, callback_identity(runtime.callback), runtime.frame_busy,
        runtime.frame_advance, runtime.frame_stopped, runtime.frame_mode, runtime.view_count,
        runtime.display_buffer, runtime.display_ready, runtime.draw_buffer, (s32)runtime.critical_depth,
        statuses[0], statuses[1], ship_psyz_interrupts_enabled(), runtime.phase};
    if (loading == 1) {
        assert(state[0] == 0 && state[2] == 0 && state[3] == 0 && state[4] == 0);
        assert(state[5] == 1 && state[6] == mode && state[8] == 0 && state[9] == 1 && state[10] == 0);
    } else {
        assert(state[0] == loading && state[2] == 7 && state[3] == (s32)busy && state[4] == 8);
        assert(state[5] == 9 && state[6] == 10 && state[8] == 1 && state[9] == 11 && state[10] == 12);
    }
    assert(state[11] == (masked ? 3 : 0) && state[14] == !masked && state[15] == 37);
    assert(fwrite(state, sizeof state, 1, out) == 1);
    for (unsigned v = 0; v < 2; ++v)
        for (unsigned i = 0; i < TAGS; ++i) {
            bool cleared = loading == 1 && v < views;
            s32 length = (s32)getlen(tables[v] + i);
            uintptr_t pointer = (uintptr_t)getaddr(tables[v] + i);
            s32 index = i == 0 && cleared ? -1 : (s32)((pointer - (uintptr_t)tables[v]) / sizeof *tables[v]);
            assert(length == (cleared ? 0 : 7));
            assert(index == (i ? (s32)i - 1 : cleared ? -1 : TAGS - 1));
            s32 tag[] = {length, index}; assert(fwrite(tag, sizeof tag, 1, out) == 1);
        }
    VSyncCallback(NULL); if (masked) ExitCriticalSection();
}
static u32 dither_seed(unsigned i)
{
    return 0xe1000600u | i;
}
static DRAWENV *display_environment(unsigned i)
{
    if (i < 2) return &display->overlay[i];
    if (i < 4) return &display->background[i - 2];
    if (i < 16) return &display->strips_and_tiles[i - 4];
    return &display->quadrants[i - 16];
}
static void lifecycle_capture(FILE *out, s32 initial, unsigned views, unsigned masked, unsigned step)
{
    s32 active = initial == 0 ? 1 : initial;
    s32 expected_callback = active == 1 && step == 2 ? 0 : initial == 0 ? 8 : 7;
    s32 state[] = {runtime.loading, runtime.resume_mode, callback_identity(runtime.callback), runtime.phase,
        runtime.frame_busy, runtime.frame_advance, runtime.frame_stopped, runtime.frame_mode,
        runtime.display_buffer, runtime.display_ready, runtime.draw_buffer, (s32)runtime.critical_depth,
        ship_psyz_interrupts_enabled(), display->dither_enabled, display->dither_bits};
    assert(state[0] == (active == 1 && step == 2 ? 0 : active));
    assert(state[1] == 2 && state[2] == expected_callback && state[3] == 0);
    assert(state[4] == 0 && state[5] == 0 && state[6] == 1);
    assert(state[7] == (active == 1 && step == 2 ? 2 : 1));
    assert(state[8] == 0 && state[9] == 1 && state[10] == 0);
    assert(state[11] == (masked ? 3 : 0) && state[12] == !masked);
    assert(state[13] == 0 && state[14] == 0);
    assert(fwrite(state, sizeof state, 1, out) == 1);
    for (unsigned i = 0; i < 20; ++i) {
        u32 code = display_environment(i)->dr_env.code[3];
        assert(code == (dither_seed(i) & ~512u));
        assert(fwrite(&code, sizeof code, 1, out) == 1);
    }
    for (unsigned v = 0; v < 2; ++v) {
        assert(statuses[v] == (v < views ? 0 : 21 + v));
        assert(fwrite(statuses + v, 1, 1, out) == 1);
        for (unsigned i = 0; i < TAGS; ++i) {
            bool cleared = v < views;
            s32 length = (s32)getlen(tables[v] + i);
            uintptr_t pointer = (uintptr_t)getaddr(tables[v] + i);
            s32 index = i == 0 && cleared ? -1 : (s32)((pointer - (uintptr_t)tables[v]) / sizeof *tables[v]);
            assert(length == (cleared ? 0 : 7));
            assert(index == (i ? (s32)i - 1 : cleared ? -1 : TAGS - 1));
            s32 tag[] = {length, index}; assert(fwrite(tag, sizeof tag, 1, out) == 1);
        }
    }
}
static void lifecycle(FILE *out, s32 loading, unsigned busy, unsigned views, s32 mode, unsigned masked)
{
    prepare(loading, busy, views, mode, masked);
    waiting_begin = true; observed_begin_wait = false; waiting_loading = loading;
    memset(display, 0, sizeof *display);
    display->dither_enabled = 1; display->dither_bits = 512;
    for (unsigned i = 0; i < 20; ++i) display_environment(i)->dr_env.code[3] = dither_seed(i);
    ship_resources_begin(&runtime, display, loading_callback);
    waiting_begin = false;
    assert(observed_begin_wait == (busy != 0));
    lifecycle_capture(out, loading, views, masked, 0);
    runtime.phase = 55;
    ship_resources_begin(&runtime, display, on_field); /* Already active: retain first callback. */
    lifecycle_capture(out, loading, views, masked, 1);
    ship_resources_finish(&runtime);
    lifecycle_capture(out, loading, views, masked, 2);
    VSyncCallback(NULL); if (masked) ExitCriticalSection();
}
int main(int argc, char **argv)
{
    assert(argc == 2); initialize(); FILE *out = fopen(argv[1], "wb"); assert(out);
    const s32 flags[] = {0,1,2,-1}, modes[] = {-3,0,5}; unsigned cases = 0;
    for (unsigned f = 0; f < 4; ++f)
        for (unsigned busy = 0; busy < 2; ++busy)
            for (unsigned views = 0; views < 3; ++views)
                for (unsigned m = 0; m < 3; ++m)
                    for (unsigned masked = 0; masked < 2; ++masked) {
                        if (flags[f] == 1 && busy && masked) continue; /* This intentionally cannot progress. */
                        scenario(out, flags[f], busy, views, modes[m], masked); ++cases;
                    }
    unsigned lifecycle_cases = 0;
    for (unsigned f = 0; f < 4; ++f)
        for (unsigned busy = 0; busy < 2; ++busy)
            for (unsigned views = 0; views < 3; ++views)
                for (unsigned m = 0; m < 3; ++m)
                    for (unsigned masked = 0; masked < 2; ++masked) {
                        if (busy && masked) continue; /* Reset must wait for an enabled field. */
                        lifecycle(out, flags[f], busy, views, modes[m], masked); ++lifecycle_cases;
                    }
    const u32 counts[] = {0,1,6,0x7fffffff,0x80000000,0xffffffff};
    for (unsigned i = 0; i < sizeof counts / sizeof *counts; ++i) {
        ship_archive_view(NULL, NULL, counts[i], UINT32_MAX);
        s32 count = ship_archive_count();
        assert((u32)count == counts[i] && fwrite(&count, 4, 1, out) == 1);
    }
    assert(fclose(out) == 0);
    free(tables[0]); free(tables[1]); free(display);
    printf("resource runtime: %u completion and %u begin/reentry/finish/IRQ/OT/display ownership cases, pointer=%zu\n", cases, lifecycle_cases, sizeof(void *));
    return 0;
}
