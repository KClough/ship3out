#ifndef WIPE_R_PROFILE_H
#define WIPE_R_PROFILE_H

#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL.h>
/* OPAQUE DIAGNOSTIC BEGIN */
#include "r_opaque_profile.h"
/* OPAQUE DIAGNOSTIC END */

typedef enum {
    R_CPU_PREPARE, R_CPU_TRACK_MODELS, R_CPU_EFFECTS, R_CPU_UPLOAD,
    R_CPU_ENCODE, R_CPU_RESOLVE, R_CPU_SUBMIT, R_CPU_STAGES
} RCpuStage;
typedef enum {
    R_GPU_UPLOAD, R_GPU_OPAQUE, R_GPU_DEPTH, R_GPU_TRANSPARENCY,
    R_GPU_RESOLVE, R_GPU_OTHER, R_GPU_STAGES
} RGpuStage;
typedef enum {
    R_GPU_UNAVAILABLE, R_GPU_PENDING, R_GPU_READY
} RGpuTimingState;

typedef struct {
    bool enabled, cache_reused;
    /* Frame IDs count all R draw/video calls, including profiling-off calls.
     * Submissions and observed completed samples count profiling-on work. */
    uint64_t frame, submissions, gpu_sample_count;
    double cpu_ms[R_CPU_STAGES], cpu_total_ms;
    RGpuTimingState gpu_state;
    char gpu_reason[128];
    double gpu_ms[R_GPU_STAGES], gpu_total_ms;
    uint64_t gpu_frame, gpu_age, gpu_dropped;
    int output_w, output_h, raster_w, raster_h, tile_w, tile_h;
    unsigned tiles, render_passes, depth_copies;
    /* OPAQUE DIAGNOSTIC BEGIN */
    ROpaqueProfile opaque;
    /* OPAQUE DIAGNOSTIC END */
} RProfile;

/* After SDL video initialization, BEFORE creating any GPU devices. A missing
 * optional adapter never prevents rendering. The adapter wraps the Vulkan
 * library SDL selects (honouring SDL_VULKAN_LIBRARY); timestamps are enabled
 * only when the active SDL GPU backend is Vulkan. */
void r_profile_init(void);
/* After all SDL GPU devices are destroyed, before SDL_Quit. */
void r_profile_quit(void);

/* Renderer-internal recording context. No clocks, queries or allocations while
 * disabled; GPU results are polled without waiting only while enabled. */
typedef struct {
    RProfile value;
    uint64_t started;
    void *gpu_context, *gpu_recording;
    bool vulkan;
    /* OPAQUE DIAGNOSTIC BEGIN */
    ROpaqueMode gpu_opaque;
    /* OPAQUE DIAGNOSTIC END */
} RProfiler;
void r_profile_frame(RProfiler *p, const char *driver);
void r_profile_cpu(RProfiler *p, RCpuStage stage, uint64_t since);
void r_profile_finish(RProfiler *p);
void r_profile_gpu_begin(RProfiler *p, unsigned markers);
void r_profile_gpu_stage(RProfiler *p, RGpuStage stage);
void r_profile_gpu_end(RProfiler *p);
void r_profile_gpu_cancel(RProfiler *p);
/* OPAQUE DIAGNOSTIC BEGIN */
ROpaqueMode r_profile_opaque_mode(void);
void r_profile_gpu_begin_opaque(RProfiler *p, unsigned markers, unsigned groups);
void r_profile_gpu_opaque_group(RProfiler *p, ROpaqueGroup group);
void r_profile_gpu_opaque_view_area(RProfiler *p, uint64_t area);
/* OPAQUE DIAGNOSTIC END */
static inline uint64_t r_profile_clock(const RProfiler *p)
{
    return p->value.enabled ? SDL_GetTicksNS() : 0;
}

#endif
