#include "r_profile.h"
#include "r_profile_vk.h"
#include <stdio.h>
#include <string.h>

#if !defined(__EMSCRIPTEN__) && !defined(__SWITCH__)
#include <SDL3/SDL_vulkan.h>
#define R_PROFILE_VULKAN_LOADER 1
static SDL_SharedObject *adapter;
static bool loaded_vulkan;
#endif

static const RVkProfileAPI *vulkan_api;
static uint64_t next_frame;
static char unavailable[128] = "No GPU timestamp adapter for this build";
/* OPAQUE DIAGNOSTIC BEGIN */
static ROpaqueMode opaque_mode;

ROpaqueMode r_profile_opaque_mode(void)
{
    return opaque_mode;
}
/* OPAQUE DIAGNOSTIC END */

void r_profile_init(void)
{
    /* OPAQUE DIAGNOSTIC BEGIN */
    const char *mode = SDL_getenv("SHIP3OUT_OPAQUE_PROFILE");
    opaque_mode = mode && !strcmp(mode, "timings") ? R_OPAQUE_TIMINGS :
                  mode && !strcmp(mode, "counters") ? R_OPAQUE_COUNTERS :
                  mode && !strcmp(mode, "coverage") ? R_OPAQUE_COVERAGE : R_OPAQUE_OFF;
    if (mode && *mode && opaque_mode == R_OPAQUE_OFF)
        SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "SHIP3OUT_OPAQUE_PROFILE expects timings, counters or coverage");
    /* OPAQUE DIAGNOSTIC END */
#ifdef R_PROFILE_VULKAN_LOADER
    if (adapter) return;
    const char *platform = SDL_GetPlatform();
    const char *extension = !strcmp(platform, "macOS") ? "dylib" :
                            !strcmp(platform, "Windows") ? "dll" : "so";
    char *path = NULL;
    if (SDL_asprintf(&path, "%sr_vulkan_profile.%s", SDL_GetBasePath(), extension) < 0) return;
    adapter = SDL_LoadObject(path);
    if (!adapter) {
        snprintf(unavailable, sizeof unavailable, "Optional Vulkan timestamp adapter unavailable");
        SDL_free(path);
        return;
    }
    const RVkProfileAPI *(*get_api)(void) =
        (const RVkProfileAPI *(*)(void))SDL_LoadFunction(adapter, "r_vk_profile_api");
    const RVkProfileAPI *api = get_api ? get_api() : NULL;
    /* Let SDL pick the platform's Vulkan library, hand it to the adapter, then
     * make the adapter SDL's Vulkan library. */
    bool ok = api && api->abi == R_VK_ABI;
    if (!ok) {
        snprintf(unavailable, sizeof unavailable, "Vulkan timestamp adapter ABI mismatch");
    } else if (!SDL_Vulkan_LoadLibrary(NULL)) {
        ok = false;
        snprintf(unavailable, sizeof unavailable, "No Vulkan library: %s", SDL_GetError());
    } else {
        ok = api->load((void (*)(void))SDL_Vulkan_GetVkGetInstanceProcAddr());
        /* OPAQUE DIAGNOSTIC BEGIN */
        if (ok) api->set_opaque_mode(opaque_mode);
        /* OPAQUE DIAGNOSTIC END */
        SDL_Vulkan_UnloadLibrary();
        ok = ok && SDL_Vulkan_LoadLibrary(path);
        if (!ok) snprintf(unavailable, sizeof unavailable, "Vulkan timestamp loader initialization failed");
    }
    if (ok) {
        vulkan_api = api;
        loaded_vulkan = true;
    } else {
        SDL_UnloadObject(adapter);
        adapter = NULL;
    }
    SDL_free(path);
#endif
}

void r_profile_quit(void)
{
#ifdef R_PROFILE_VULKAN_LOADER
    vulkan_api = NULL;
    if (loaded_vulkan) SDL_Vulkan_UnloadLibrary();
    loaded_vulkan = false;
    if (adapter) SDL_UnloadObject(adapter);
    adapter = NULL;
#endif
}

static void gpu_result(RProfiler *p, const RVkResult *result)
{
    RProfile *value = &p->value;
    value->gpu_state = !result->supported ? R_GPU_UNAVAILABLE : result->ready ? R_GPU_READY : R_GPU_PENDING;
    snprintf(value->gpu_reason, sizeof value->gpu_reason, "%s", result->reason);
    value->gpu_dropped = result->dropped;
    if (!result->ready) return;
    if (value->gpu_frame != result->frame) value->gpu_sample_count++;
    value->gpu_frame = result->frame;
    value->gpu_age = value->frame - result->frame;
    value->gpu_total_ms = result->total_ms;
    _Static_assert((int)R_GPU_STAGES == R_VK_STAGES, "Vulkan profile stage ABI");
    memcpy(value->gpu_ms, result->ms, sizeof value->gpu_ms);
    /* OPAQUE DIAGNOSTIC BEGIN */
    _Static_assert((int)R_GPU_OPAQUE == R_VK_OPAQUE_STAGE, "Vulkan opaque stage ABI");
    value->opaque = result->opaque;
    /* OPAQUE DIAGNOSTIC END */
}

void r_profile_frame(RProfiler *p, const char *driver)
{
    p->value.frame = ++next_frame;
    p->value.cache_reused = false;
    /* OPAQUE DIAGNOSTIC BEGIN */
    p->gpu_opaque = R_OPAQUE_OFF;
    /* OPAQUE DIAGNOSTIC END */
    if (!p->value.enabled) return;
    p->started = SDL_GetTicksNS();
    RProfile *value = &p->value;
    value->render_passes = value->depth_copies = 0;
    memset(value->cpu_ms, 0, sizeof value->cpu_ms);
    value->cpu_total_ms = 0;
    p->gpu_recording = NULL;
    p->vulkan = driver && strcmp(driver, "vulkan") == 0;
    if (!p->vulkan) {
        value->gpu_state = R_GPU_UNAVAILABLE;
        snprintf(value->gpu_reason, sizeof value->gpu_reason, "SDL %s: no execution timestamp adapter", driver ? driver : "GPU");
    } else if (!vulkan_api) {
        value->gpu_state = R_GPU_UNAVAILABLE;
        snprintf(value->gpu_reason, sizeof value->gpu_reason, "%s", unavailable);
    } else if (p->gpu_context) {
        RVkResult result;
        vulkan_api->poll(p->gpu_context, &result);
        gpu_result(p, &result);
    } else {
        value->gpu_state = R_GPU_PENDING;
        snprintf(value->gpu_reason, sizeof value->gpu_reason, "Waiting for a rendered Vulkan frame");
    }
}

void r_profile_cpu(RProfiler *p, RCpuStage stage, uint64_t since)
{
    if (p->value.enabled) p->value.cpu_ms[stage] += (SDL_GetTicksNS() - since) / 1000000.0;
}

void r_profile_finish(RProfiler *p)
{
    if (p->value.enabled) p->value.cpu_total_ms = (SDL_GetTicksNS() - p->started) / 1000000.0;
}

void r_profile_gpu_begin(RProfiler *p, unsigned markers)
{
    if (!p->value.enabled || !p->vulkan || !vulkan_api) return;
    RVkResult result;
    p->gpu_recording = vulkan_api->begin(p->value.frame, markers, &p->gpu_context, &result);
    gpu_result(p, &result);
}

/* OPAQUE DIAGNOSTIC BEGIN */
void r_profile_gpu_begin_opaque(RProfiler *p, unsigned markers, unsigned groups)
{
    if (opaque_mode == R_OPAQUE_OFF || !groups) {
        r_profile_gpu_begin(p, markers);
        return;
    }
    if (!p->value.enabled || !p->vulkan || !vulkan_api) return;
    RVkResult result;
    p->gpu_recording = vulkan_api->begin_opaque(p->value.frame, markers, groups, &p->gpu_context, &result, &p->gpu_opaque);
    gpu_result(p, &result);
}

void r_profile_gpu_opaque_group(RProfiler *p, ROpaqueGroup group)
{
    vulkan_api->opaque_group(p->gpu_recording, group);
}

void r_profile_gpu_opaque_view_area(RProfiler *p, uint64_t area)
{
    vulkan_api->opaque_view_area(p->gpu_recording, area);
}
/* OPAQUE DIAGNOSTIC END */

void r_profile_gpu_stage(RProfiler *p, RGpuStage stage)
{
    if (p->value.enabled && p->gpu_recording) vulkan_api->stage(p->gpu_recording, stage);
}

void r_profile_gpu_end(RProfiler *p)
{
    if (p->value.enabled && p->gpu_recording) vulkan_api->end(p->gpu_recording);
}

void r_profile_gpu_cancel(RProfiler *p)
{
    if (p->value.enabled && p->gpu_recording) vulkan_api->cancel(p->gpu_recording);
    p->gpu_recording = NULL;
}
