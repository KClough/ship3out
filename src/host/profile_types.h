#ifndef SHIP_HOST_PROFILE_TYPES_H
#define SHIP_HOST_PROFILE_TYPES_H

#include "../r/r_profile.h"
#include <stdbool.h>
#include <stdio.h>

/* --- a debug tool, not part of the emulator -------------------------------
 * `SHIP3OUT_PHASES=1 ./build/ship3out ...` splits each turn of the main loop
 * into input, the wait for the machines, race synchronization, the state
 * comparison and present, and writes the mean milliseconds per frame of each
 * to stderr as the program stops.  It answers one question, which nothing
 * else does: how much of a frame this process spends itself and how much it
 * spends waiting.  The wait is a whole machine frame, so expect it to hold
 * almost all of the total; compare also holds the --screenshot-at writes, and
 * present holds the pacing sleep, so a paused or --turbo run reads nothing
 * like a paced one.  Unset, empty or "0" measures and prints nothing.
 */
enum { PHASE_DBG_INPUT, PHASE_DBG_WAIT, PHASE_DBG_SYNC, PHASE_DBG_COMPARE, PHASE_DBG_PRESENT, PHASE_DBG_COUNT };

enum {
    PERF_INPUT, PERF_MACHINE, PERF_DECODE, PERF_ANALYSIS, PERF_RENDER, PERF_COMPOSE, PERF_PRESENT, PERF_PACE,
    PERF_GAME = 8, PERF_VISIT = PERF_GAME + 7, PERF_ASK_WAIT, PERF_HEADER_WAIT, PERF_SCENE_TRANSFER,
    PERF_R = 24, PERF_GPU = 40
};

enum { PERF_BATCH_FRAMES = 256, PERF_HOST_COUNT = PERF_PACE + 1, PERF_GAME_COUNT = PERF_SCENE_TRANSFER - PERF_GAME + 1 };
typedef struct {
    uint64_t elapsed, frame_time, budget, ticks, r_frame, gpu_frame, submitted, gpu_dropped, replies;
    uint64_t request_age;
    bool overlap;
    uint32_t field, race_clock;
    unsigned steps, tiles, passes, depth_copies;
    int raster_w, raster_h, output_w, output_h, tile_w, tile_h;
    bool racing, turbo, vsync, cached;
    uint64_t host[PERF_HOST_COUNT], game[PERF_GAME_COUNT];
    uint64_t cpu[R_CPU_STAGES + 1], gpu[R_GPU_STAGES + 1];
} PerfSample;

typedef struct PerfBatch {
    struct PerfBatch *next;
    unsigned count;
    PerfSample samples[PERF_BATCH_FRAMES];
    /* OPAQUE DIAGNOSTIC BEGIN: allocated only for opt-in captures. */
    ROpaqueProfile opaque[];
    /* OPAQUE DIAGNOSTIC END */
} PerfBatch;

typedef struct {
    FILE *file;
    PerfBatch *first, *last;
    uint64_t origin, gpu_frame;
    uint64_t request_ns;
    bool overlap;
    /* OPAQUE DIAGNOSTIC BEGIN */
    bool opaque;
    /* OPAQUE DIAGNOSTIC END */
} PerfCapture;

#endif
