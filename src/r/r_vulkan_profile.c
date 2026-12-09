/* Optional SDL Vulkan loader adapter. SDL chooses the platform's Vulkan
 * library; this adapter wraps that library's vkGetInstanceProcAddr. Every
 * other native entry point comes from Vulkan's own proc-address lookups, and
 * all handles from intercepted PUBLIC calls, never from SDL's private objects.
 * Recording selection happens immediately after SDL_AcquireGPUCommandBuffer;
 * subsequent stamps retain that exact native command buffer, even if SDL
 * begins another buffer internally.
 *
 * Results use availability bits, never WAIT, fences of our own, queue/device
 * idle, or extra render passes. Pools live until native device destruction,
 * whose caller already owns Vulkan's idle requirement. */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* dladdr, RTLD_NOLOAD */
#endif
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "r_profile_vk.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS 8
#define MAX_QUERIES 65536u

typedef struct Device Device;
typedef struct Pool Pool;
typedef struct Command Command;
typedef struct Retired Retired;
struct Retired { VkQueryPool pool; Retired *next; };
/* OPAQUE DIAGNOSTIC BEGIN */
/* Statistics: vertex, fragment, available. Occlusion: samples, available. */
typedef uint64_t StatsRow[3];
/* OPAQUE DIAGNOSTIC END */
typedef struct {
    Device *device;
    VkQueryPool pool;
    VkCommandBuffer command;
    VkFence fence;
    uint64_t *results;
    unsigned *stages;
    uint64_t frame;
    unsigned capacity, count, current, bits;
    bool occupied, submitted, complete;
    /* OPAQUE DIAGNOSTIC BEGIN */
    ROpaqueMode opaque_mode;
    VkQueryPool stats_pool;
    StatsRow *stats_results;
    ROpaqueGroup *stats_groups;
    unsigned stats_capacity, stats_count;
    uint64_t view_area;
    /* OPAQUE DIAGNOSTIC END */
} Sample;
struct Pool { VkCommandPool handle; unsigned bits; Pool *next; };
struct Command { VkCommandBuffer handle; VkCommandPool pool; Device *device; unsigned bits; Command *next; };
struct Device {
    VkDevice handle;
    float period;
    unsigned *bits, family_count;
    PFN_vkGetDeviceProcAddr proc;
    PFN_vkDestroyDevice destroy;
    PFN_vkCreateCommandPool create_pool;
    PFN_vkDestroyCommandPool destroy_pool;
    PFN_vkAllocateCommandBuffers allocate;
    PFN_vkFreeCommandBuffers free_commands;
    PFN_vkBeginCommandBuffer begin;
    PFN_vkCreateQueryPool create_queries;
    PFN_vkDestroyQueryPool destroy_queries;
    PFN_vkCmdResetQueryPool reset_queries;
    PFN_vkCmdWriteTimestamp timestamp;
    PFN_vkGetQueryPoolResults query_results;
    PFN_vkGetFenceStatus fence_status;
    /* OPAQUE DIAGNOSTIC BEGIN */
    PFN_vkCmdBeginQuery begin_query;
    PFN_vkCmdEndQuery end_query;
    bool diagnostic_queries;
    /* OPAQUE DIAGNOSTIC END */
    Pool *pools;
    Command *commands;
    Retired *retired;
    Sample slots[SLOTS];
    RVkResult latest;
    Device *next;
};

static void *loader;
static PFN_vkGetInstanceProcAddr native_proc;
static PFN_vkGetDeviceProcAddr native_device_proc;
static PFN_vkCreateDevice native_create_device;
static PFN_vkGetPhysicalDeviceProperties native_properties;
static PFN_vkGetPhysicalDeviceQueueFamilyProperties native_families;
/* OPAQUE DIAGNOSTIC BEGIN */
static PFN_vkGetPhysicalDeviceFeatures native_features;
/* OPAQUE DIAGNOSTIC END */
static PFN_vkQueueSubmit native_submit;
static PFN_vkResetFences native_reset_fences;
static PFN_vkDestroyFence native_destroy_fence;
static PFN_vkBeginCommandBuffer native_begin;
static Device *devices;
static atomic_flag registry_lock = ATOMIC_FLAG_INIT;
static _Thread_local Command *last_command;

/* OPAQUE DIAGNOSTIC BEGIN */
static ROpaqueMode opaque_mode;

static void set_opaque_mode(ROpaqueMode mode)
{
    opaque_mode = mode;
}
/* OPAQUE DIAGNOSTIC END */

static void lock(void) { while (atomic_flag_test_and_set_explicit(&registry_lock, memory_order_acquire)) {} }
static void unlock(void) { atomic_flag_clear_explicit(&registry_lock, memory_order_release); }

/* Wrap the vkGetInstanceProcAddr SDL resolved, pinning the already-loaded
 * module that holds it so SDL can unload its own reference. */
static int load_loader(void (*instance_proc)(void))
{
    lock();
    if (!loader && instance_proc) {
#ifdef _WIN32
        HMODULE module;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void *)instance_proc, &module))
            loader = module;
#else
        Dl_info info;
        if (dladdr((void *)instance_proc, &info) && info.dli_fname)
            loader = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD);
#endif
        if (loader) native_proc = (PFN_vkGetInstanceProcAddr)instance_proc;
    }
    const bool ok = loader != NULL;
    unlock();
    return ok;
}

__attribute__((destructor)) static void unload_loader(void)
{
#ifdef _WIN32
    if (loader) FreeLibrary(loader);
#else
    if (loader) dlclose(loader);
#endif
}

static Device *find_device(VkDevice handle)
{
    lock();
    Device *d = devices;
    while (d && d->handle != handle) d = d->next;
    unlock();
    return d;
}

static void reason(Device *d, const char *text)
{
    snprintf(d->latest.reason, sizeof d->latest.reason, "%s", text);
}

/* OPAQUE DIAGNOSTIC BEGIN */
static void collect_stats(Sample *s, ROpaqueProfile *opaque)
{
    if (!s->stats_count) return;
    Device *d = s->device;
    if (d->query_results(d->handle, s->stats_pool, 0, s->stats_count,
        s->stats_count * sizeof *s->stats_results, s->stats_results, sizeof *s->stats_results,
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT) != VK_SUCCESS)
        return;
    const bool coverage = s->opaque_mode == R_OPAQUE_COVERAGE;
    for (unsigned q = 0; q < s->stats_count; q++)
        if (!s->stats_results[q][coverage ? 1 : 2]) return;
    for (unsigned q = 0; q < s->stats_count; q++) {
        const ROpaqueGroup group = s->stats_groups[q];
        if (coverage) {
            opaque->coverage[group - R_COVER_VIEW_TRACK] += s->stats_results[q][0];
        } else {
            opaque->vertex[group] += s->stats_results[q][0];
            opaque->fragment[group] += s->stats_results[q][1];
        }
    }
    opaque->counted = !coverage;
    opaque->covered = coverage;
    opaque->view_area = s->view_area;
}

static bool reserve_stats(Sample *s, unsigned groups)
{
    if (s->stats_capacity >= groups) return true;
    Device *d = s->device;
    Retired *retired = s->stats_pool ? malloc(sizeof *retired) : NULL;
    StatsRow *results = malloc(groups * sizeof *results);
    ROpaqueGroup *labels = malloc(groups * sizeof *labels);
    VkQueryPool pool;
    VkQueryPoolCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
        .queryType = s->opaque_mode == R_OPAQUE_COVERAGE ? VK_QUERY_TYPE_OCCLUSION : VK_QUERY_TYPE_PIPELINE_STATISTICS,
        .queryCount = groups,
        .pipelineStatistics = s->opaque_mode == R_OPAQUE_COUNTERS ?
            VK_QUERY_PIPELINE_STATISTIC_VERTEX_SHADER_INVOCATIONS_BIT |
            VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT : 0,
    };
    if ((s->stats_pool && !retired) || !results || !labels ||
        d->create_queries(d->handle, &info, NULL, &pool) != VK_SUCCESS) {
        free(retired);
        free(results);
        free(labels);
        return false;
    }
    if (retired) {
        *retired = (Retired){ s->stats_pool, d->retired };
        d->retired = retired;
    }
    free(s->stats_results);
    free(s->stats_groups);
    s->stats_pool = pool;
    s->stats_results = results;
    s->stats_groups = labels;
    s->stats_capacity = groups;
    return true;
}
/* OPAQUE DIAGNOSTIC END */

static void poll(void *context, RVkResult *result)
{
    Device *d = context;
    lock();
    for (unsigned i = 0; i < SLOTS; i++) {
        Sample *s = &d->slots[i];
        if (!s->occupied || !s->submitted) continue;
        /* Query availability alone can still belong to the previous use while
         * this recording's GPU-side reset is queued. Borrow SDL's EXISTING
         * submission fence only as a readiness gate, never as a time source. */
        if (!s->complete) {
            if (!s->fence) continue;
            const VkResult fence_status = d->fence_status(d->handle, s->fence);
            if (fence_status == VK_NOT_READY) continue;
            if (fence_status != VK_SUCCESS) {
                reason(d, "Vulkan timestamp completion check failed");
                d->latest.supported = 0;
                continue;
            }
            s->complete = true;
        }
        const VkResult status = d->query_results(d->handle, s->pool, 0, s->count,
            (size_t)s->count * 2 * sizeof(uint64_t), s->results, 2 * sizeof(uint64_t),
            VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
        if (status != VK_SUCCESS && status != VK_NOT_READY) {
            reason(d, "Vulkan timestamp readback failed");
            d->latest.supported = 0;
            continue;
        }
        bool ready = true;
        for (unsigned q = 0; q < s->count; q++) ready &= s->results[q * 2 + 1] != 0;
        if (!ready) continue;
        if (!d->latest.ready || s->frame > d->latest.frame) {
            const uint64_t mask = s->bits == 64 ? UINT64_MAX : (UINT64_C(1) << s->bits) - 1;
            memset(d->latest.ms, 0, sizeof d->latest.ms);
            /* OPAQUE DIAGNOSTIC BEGIN */
            d->latest.opaque = (ROpaqueProfile){ .timed = s->opaque_mode == R_OPAQUE_TIMINGS };
            collect_stats(s, &d->latest.opaque);
            /* OPAQUE DIAGNOSTIC END */
            for (unsigned q = 1; q < s->count; q++) {
                const uint64_t ticks = (s->results[q * 2] - s->results[(q - 1) * 2]) & mask;
                /* OPAQUE DIAGNOSTIC BEGIN */
                unsigned stage = s->stages[q - 1];
                const double ms = ticks * (double)d->period / 1000000.0;
                if (stage >= R_VK_STAGES) {
                    d->latest.opaque.ms[stage - R_VK_STAGES] += ms;
                    stage = R_VK_OPAQUE_STAGE;
                }
                d->latest.ms[stage] += ms;
                /* OPAQUE DIAGNOSTIC END */
            }
            const uint64_t ticks = (s->results[(s->count - 1) * 2] - s->results[0]) & mask;
            d->latest.total_ms = ticks * (double)d->period / 1000000.0;
            d->latest.frame = s->frame;
            d->latest.ready = 1;
            reason(d, "Vulkan execution timestamps");
        }
        s->occupied = s->submitted = false;
    }
    *result = d->latest;
    unlock();
}

/* OPAQUE DIAGNOSTIC BEGIN: zero groups preserves the base timestamp path. */
static void *begin_opaque(uint64_t frame, unsigned queries, unsigned groups, void **context,
                          RVkResult *result, ROpaqueMode *active)
/* OPAQUE DIAGNOSTIC END */
{
    Command *command = last_command;
    /* Consume the acquisition. A stale begin from unrelated SDL work cannot be
     * silently re-used for a second renderer recording. */
    last_command = NULL;
    if (!command) {
        memset(result, 0, sizeof *result);
        snprintf(result->reason, sizeof result->reason, "No intercepted Vulkan command acquisition");
        return NULL;
    }
    Device *d = command->device;
    *context = d;
    poll(d, result);
    if (!command->bits || !d->latest.supported) {
        snprintf(result->reason, sizeof result->reason, "Vulkan queue lacks supported timestamp queries");
        result->supported = 0;
        return NULL;
    }
    if (queries < 2 || queries > MAX_QUERIES) {
        d->latest.dropped++;
        reason(d, "Timestamp marker capacity exceeded");
        *result = d->latest;
        return NULL;
    }
    /* OPAQUE DIAGNOSTIC BEGIN */
    ROpaqueMode mode = R_OPAQUE_OFF;
    if (groups && opaque_mode == R_OPAQUE_TIMINGS && groups <= (MAX_QUERIES - queries) / 2) {
        mode = R_OPAQUE_TIMINGS;
        queries += 2 * groups;
    } else if (groups && groups <= MAX_QUERIES && d->diagnostic_queries) {
        mode = opaque_mode;
    }
    /* OPAQUE DIAGNOSTIC END */
    Sample *s = NULL;
    for (unsigned i = 0; i < SLOTS; i++) if (!d->slots[i].occupied) { s = &d->slots[i]; break; }
    if (!s) {
        d->latest.dropped++;
        reason(d, "GPU timestamp ring full; sample skipped without waiting");
        *result = d->latest;
        return NULL;
    }
    if (s->capacity < queries) {
        Retired *retired = s->pool ? malloc(sizeof *retired) : NULL;
        uint64_t *results = malloc((size_t)queries * 2 * sizeof *results);
        unsigned *stages = malloc((size_t)queries * sizeof *stages);
        VkQueryPool pool;
        VkQueryPoolCreateInfo info = { .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = queries };
        if ((s->pool && !retired) || !results || !stages ||
            d->create_queries(d->handle, &info, NULL, &pool) != VK_SUCCESS) {
            free(retired);
            free(results);
            free(stages);
            d->latest.dropped++;
            reason(d, "Cannot allocate Vulkan timestamp queries");
            *result = d->latest;
            return NULL;
        }
        /* Keep replaced pools until device teardown; no extra synchronization
         * is needed even when a recording was cancelled by SDL. */
        if (retired) {
            *retired = (Retired){ s->pool, d->retired };
            d->retired = retired;
        }
        free(s->results);
        free(s->stages);
        s->pool = pool;
        s->results = results;
        s->stages = stages;
        s->capacity = queries;
    }
    s->device = d;
    s->command = command->handle;
    s->frame = frame;
    s->bits = command->bits;
    lock();
    s->fence = VK_NULL_HANDLE;
    s->complete = false;
    s->occupied = true;
    s->submitted = false;
    unlock();
    s->count = 1;
    s->current = R_VK_STAGES - 1;
    /* OPAQUE DIAGNOSTIC BEGIN */
    s->opaque_mode = mode;
    s->stats_count = 0;
    s->view_area = 0;
    if (mode == R_OPAQUE_COUNTERS || mode == R_OPAQUE_COVERAGE) {
        if (reserve_stats(s, groups))
            d->reset_queries(s->command, s->stats_pool, 0, groups);
        else
            s->opaque_mode = R_OPAQUE_OFF;
    }
    if (active) *active = s->opaque_mode;
    /* OPAQUE DIAGNOSTIC END */
    d->reset_queries(s->command, s->pool, 0, s->capacity);
    d->timestamp(s->command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s->pool, 0);
    return s;
}

/* OPAQUE DIAGNOSTIC BEGIN */
static void *begin(uint64_t frame, unsigned queries, void **context, RVkResult *result)
{
    return begin_opaque(frame, queries, 0, context, result, NULL);
}
/* OPAQUE DIAGNOSTIC END */

static void stage(void *recording, unsigned next)
{
    Sample *s = recording;
    /* OPAQUE DIAGNOSTIC BEGIN */
    if (s->count >= s->capacity || next >= R_VK_STAGES + R_OPAQUE_GROUPS) return;
    /* OPAQUE DIAGNOSTIC END */
    s->stages[s->count - 1] = s->current;
    s->device->timestamp(s->command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s->pool, s->count++);
    s->current = next;
}

/* OPAQUE DIAGNOSTIC BEGIN */
static void opaque_group(void *recording, ROpaqueGroup group)
{
    Sample *s = recording;
    if (s->opaque_mode == R_OPAQUE_TIMINGS) {
        stage(s, group == R_OPAQUE_GROUPS ? R_VK_OPAQUE_STAGE : R_VK_STAGES + (unsigned)group);
    } else if (s->opaque_mode == R_OPAQUE_COUNTERS || s->opaque_mode == R_OPAQUE_COVERAGE) {
        const bool coverage = s->opaque_mode == R_OPAQUE_COVERAGE;
        if (group == R_OPAQUE_GROUPS) {
            s->device->end_query(s->command, s->stats_pool, s->stats_count++);
        } else {
            s->stats_groups[s->stats_count] = group;
            s->device->begin_query(s->command, s->stats_pool, s->stats_count,
                                   coverage ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
        }
    }
}

static void opaque_view_area(void *recording, uint64_t area)
{
    Sample *s = recording;
    s->view_area += area;
}
/* OPAQUE DIAGNOSTIC END */

static void end(void *recording)
{
    Sample *s = recording;
    stage(s, R_VK_STAGES - 1);
}

static void cancel(void *recording)
{
    Sample *s = recording;
    lock();
    s->occupied = s->submitted = false;
    unlock();
}

const RVkProfileAPI *r_vk_profile_api(void)
{
    /* OPAQUE DIAGNOSTIC BEGIN */
    static const RVkProfileAPI api = { R_VK_ABI, load_loader, begin, stage, end, cancel, poll,
                                      set_opaque_mode, begin_opaque, opaque_group, opaque_view_area };
    /* OPAQUE DIAGNOSTIC END */
    return &api;
}

/* OPAQUE DIAGNOSTIC BEGIN */
static bool enable_diagnostic_queries(VkPhysicalDevice physical, VkDeviceCreateInfo *info,
                                      VkPhysicalDeviceFeatures2 *copy)
{
    VkPhysicalDeviceFeatures supported;
    native_features(physical, &supported);
    const bool coverage = opaque_mode == R_OPAQUE_COVERAGE;
    if (!(coverage ? supported.occlusionQueryPrecise : supported.pipelineStatisticsQuery)) return false;
    const VkPhysicalDeviceFeatures2 *features = NULL;
    for (const VkBaseInStructure *next = info->pNext; next; next = next->pNext) {
        if (next->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) {
            features = (const VkPhysicalDeviceFeatures2 *)next;
            break;
        }
    }
    if (features) {
        if (coverage ? features->features.occlusionQueryPrecise : features->features.pipelineStatisticsQuery) return true;
        if (features != info->pNext) return false; /* Do not modify the caller's feature chain. */
        *copy = *features;
        info->pNext = copy;
    } else {
        copy->features = info->pEnabledFeatures ? *info->pEnabledFeatures : (VkPhysicalDeviceFeatures){0};
        info->pEnabledFeatures = &copy->features;
    }
    if (coverage) copy->features.occlusionQueryPrecise = VK_TRUE;
    else copy->features.pipelineStatisticsQuery = VK_TRUE;
    return true;
}
/* OPAQUE DIAGNOSTIC END */

static VKAPI_ATTR VkResult VKAPI_CALL hooked_create_device(VkPhysicalDevice physical,
    const VkDeviceCreateInfo *info, const VkAllocationCallbacks *allocator, VkDevice *out)
{
    /* OPAQUE DIAGNOSTIC BEGIN */
    bool diagnostic_queries = false;
    VkDeviceCreateInfo requested;
    VkPhysicalDeviceFeatures2 features;
    if ((opaque_mode == R_OPAQUE_COUNTERS || opaque_mode == R_OPAQUE_COVERAGE) && native_features) {
        requested = *info;
        diagnostic_queries = enable_diagnostic_queries(physical, &requested, &features);
        if (diagnostic_queries) info = &requested;
    }
    /* OPAQUE DIAGNOSTIC END */
    VkResult result = native_create_device(physical, info, allocator, out);
    if (result != VK_SUCCESS) return result;
    Device *d = calloc(1, sizeof *d);
    if (!d) return result; /* Native rendering remains usable without profiling. */
    d->handle = *out;
    d->proc = native_device_proc;
#define LOAD(field, name) d->field = (PFN_##name)d->proc(d->handle, #name)
    LOAD(destroy, vkDestroyDevice);
    LOAD(create_pool, vkCreateCommandPool);
    LOAD(destroy_pool, vkDestroyCommandPool);
    LOAD(allocate, vkAllocateCommandBuffers);
    LOAD(free_commands, vkFreeCommandBuffers);
    LOAD(begin, vkBeginCommandBuffer);
    LOAD(create_queries, vkCreateQueryPool);
    LOAD(destroy_queries, vkDestroyQueryPool);
    LOAD(reset_queries, vkCmdResetQueryPool);
    LOAD(timestamp, vkCmdWriteTimestamp);
    LOAD(query_results, vkGetQueryPoolResults);
    LOAD(fence_status, vkGetFenceStatus);
    /* OPAQUE DIAGNOSTIC BEGIN */
    if (diagnostic_queries) {
        LOAD(begin_query, vkCmdBeginQuery);
        LOAD(end_query, vkCmdEndQuery);
        d->diagnostic_queries = d->begin_query && d->end_query;
    }
    /* OPAQUE DIAGNOSTIC END */
#undef LOAD
    VkPhysicalDeviceProperties properties;
    native_properties(physical, &properties);
    d->period = properties.limits.timestampPeriod;
    native_families(physical, &d->family_count, NULL);
    VkQueueFamilyProperties *families = calloc(d->family_count, sizeof *families);
    d->bits = calloc(d->family_count, sizeof *d->bits);
    if (families && d->bits) {
        native_families(physical, &d->family_count, families);
        for (unsigned i = 0; i < d->family_count; i++) d->bits[i] = families[i].timestampValidBits;
    }
    free(families);
    d->latest.supported = d->create_queries && d->destroy_queries && d->reset_queries &&
        d->timestamp && d->query_results && d->period > 0;
    reason(d, d->latest.supported ? "Waiting for asynchronous Vulkan timestamps" : "Vulkan timestamp functions unavailable");
    lock();
    d->next = devices;
    devices = d;
    unlock();
    return result;
}

static VKAPI_ATTR VkResult VKAPI_CALL hooked_create_pool(VkDevice handle,
    const VkCommandPoolCreateInfo *info, const VkAllocationCallbacks *allocator, VkCommandPool *out)
{
    Device *d = find_device(handle);
    PFN_vkCreateCommandPool call = d ? d->create_pool : (PFN_vkCreateCommandPool)native_device_proc(handle, "vkCreateCommandPool");
    const VkResult result = call(handle, info, allocator, out);
    if (result == VK_SUCCESS && d) {
        Pool *p = malloc(sizeof *p);
        if (p) {
            *p = (Pool){ .handle = *out,
                .bits = d->bits && info->queueFamilyIndex < d->family_count ? d->bits[info->queueFamilyIndex] : 0 };
            lock(); p->next = d->pools; d->pools = p; unlock();
        }
    }
    return result;
}

static VKAPI_ATTR VkResult VKAPI_CALL hooked_allocate(VkDevice handle,
    const VkCommandBufferAllocateInfo *info, VkCommandBuffer *out)
{
    Device *d = find_device(handle);
    PFN_vkAllocateCommandBuffers call = d ? d->allocate : (PFN_vkAllocateCommandBuffers)native_device_proc(handle, "vkAllocateCommandBuffers");
    const VkResult result = call(handle, info, out);
    if (result == VK_SUCCESS && d) {
        lock();
        Pool *pool = d->pools;
        while (pool && pool->handle != info->commandPool) pool = pool->next;
        for (unsigned i = 0; i < info->commandBufferCount; i++) {
            Command *c = malloc(sizeof *c);
            if (!c) continue;
            *c = (Command){ out[i], info->commandPool, d, pool ? pool->bits : 0, d->commands };
            d->commands = c;
        }
        unlock();
    }
    return result;
}

static VKAPI_ATTR VkResult VKAPI_CALL hooked_begin(VkCommandBuffer command, const VkCommandBufferBeginInfo *info)
{
    lock();
    Command *c = NULL;
    for (Device *d = devices; d && !c; d = d->next)
        for (c = d->commands; c && c->handle != command; c = c->next) {}
    unlock();
    PFN_vkBeginCommandBuffer call = c ? c->device->begin : native_begin;
    const VkResult result = call(command, info);
    last_command = result == VK_SUCCESS ? c : NULL;
    return result;
}

static void forget_commands(Device *d, VkCommandPool pool, uint32_t count, const VkCommandBuffer *commands)
{
    Command **link = &d->commands;
    while (*link) {
        Command *c = *link;
        bool remove = commands == NULL && c->pool == pool;
        for (uint32_t i = 0; commands && i < count; i++) remove |= c->handle == commands[i];
        if (!remove) { link = &c->next; continue; }
        if (last_command == c) last_command = NULL;
        *link = c->next;
        free(c);
    }
}

static VKAPI_ATTR void VKAPI_CALL hooked_free(VkDevice handle, VkCommandPool pool,
    uint32_t count, const VkCommandBuffer *commands)
{
    Device *d = find_device(handle);
    PFN_vkFreeCommandBuffers call = d ? d->free_commands : (PFN_vkFreeCommandBuffers)native_device_proc(handle, "vkFreeCommandBuffers");
    if (d) { lock(); forget_commands(d, pool, count, commands); unlock(); }
    call(handle, pool, count, commands);
}

static VKAPI_ATTR void VKAPI_CALL hooked_destroy_pool(VkDevice handle, VkCommandPool pool,
    const VkAllocationCallbacks *allocator)
{
    Device *d = find_device(handle);
    PFN_vkDestroyCommandPool call = d ? d->destroy_pool : (PFN_vkDestroyCommandPool)native_device_proc(handle, "vkDestroyCommandPool");
    if (d) {
        lock();
        forget_commands(d, pool, 0, NULL);
        Pool **link = &d->pools;
        while (*link && (*link)->handle != pool) link = &(*link)->next;
        if (*link) { Pool *p = *link; *link = p->next; free(p); }
        unlock();
    }
    call(handle, pool, allocator);
}

static VKAPI_ATTR void VKAPI_CALL hooked_destroy_device(VkDevice handle, const VkAllocationCallbacks *allocator)
{
    Device *d = find_device(handle);
    if (!d) {
        ((PFN_vkDestroyDevice)native_device_proc(handle, "vkDestroyDevice"))(handle, allocator);
        return;
    }
    lock();
    Device **link = &devices;
    while (*link != d) link = &(*link)->next;
    *link = d->next;
    unlock();
    for (unsigned i = 0; i < SLOTS; i++) {
        if (d->slots[i].pool) d->destroy_queries(handle, d->slots[i].pool, NULL);
        free(d->slots[i].results);
        free(d->slots[i].stages);
        /* OPAQUE DIAGNOSTIC BEGIN */
        if (d->slots[i].stats_pool) d->destroy_queries(handle, d->slots[i].stats_pool, NULL);
        free(d->slots[i].stats_results);
        free(d->slots[i].stats_groups);
        /* OPAQUE DIAGNOSTIC END */
    }
    while (d->retired) {
        Retired *r = d->retired;
        d->retired = r->next;
        d->destroy_queries(handle, r->pool, NULL);
        free(r);
    }
    while (d->commands) { Command *c = d->commands; d->commands = c->next; if (last_command == c) last_command = NULL; free(c); }
    while (d->pools) { Pool *p = d->pools; d->pools = p->next; free(p); }
    free(d->bits);
    d->destroy(handle, allocator);
    free(d);
}

static VKAPI_ATTR VkResult VKAPI_CALL hooked_submit(VkQueue queue, uint32_t count,
    const VkSubmitInfo *submits, VkFence fence)
{
    lock();
    const VkResult result = native_submit(queue, count, submits, fence);
    if (result == VK_SUCCESS)
        for (Device *d = devices; d; d = d->next)
            for (unsigned i = 0; i < SLOTS; i++) {
                Sample *s = &d->slots[i];
                if (!s->occupied || s->submitted) continue;
                for (uint32_t submit = 0; submit < count; submit++)
                    for (uint32_t command = 0; command < submits[submit].commandBufferCount; command++)
                        if (submits[submit].pCommandBuffers[command] == s->command) {
                            s->fence = fence;
                            s->submitted = true;
                            if (!fence) {
                                d->latest.supported = 0;
                                reason(d, "Vulkan timestamp submission has no completion fence");
                            }
                        }
            }
    unlock();
    return result;
}

static void completed_fence(VkDevice handle, VkFence fence)
{
    if (!fence) return;
    for (Device *d = devices; d; d = d->next)
        if (d->handle == handle)
            for (unsigned i = 0; i < SLOTS; i++) {
                Sample *s = &d->slots[i];
                if (s->occupied && s->submitted && s->fence == fence) s->complete = true;
            }
}

static VKAPI_ATTR VkResult VKAPI_CALL hooked_reset_fences(VkDevice handle, uint32_t count, const VkFence *fences)
{
    lock();
    const VkResult result = native_reset_fences(handle, count, fences);
    if (result == VK_SUCCESS)
        for (uint32_t i = 0; i < count; i++) completed_fence(handle, fences[i]);
    unlock();
    return result;
}

static VKAPI_ATTR void VKAPI_CALL hooked_destroy_fence(VkDevice handle, VkFence fence,
    const VkAllocationCallbacks *allocator)
{
    lock();
    completed_fence(handle, fence);
    native_destroy_fence(handle, fence, allocator);
    unlock();
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL hooked_device_proc(VkDevice device, const char *name);
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance instance, const char *name);

/* Hooks call natives from instance-level lookups only: those dispatch on the
 * handle, so they serve every device of the instance. A device-level lookup
 * returns one driver's function and is never stored; with two GPUs (SDL's
 * low-power adapter) it would receive the other driver's handles. */
static PFN_vkVoidFunction intercept(VkInstance instance, const char *name, PFN_vkVoidFunction real)
{
    if (!real) return NULL;
    if (strcmp(name, "vkGetInstanceProcAddr") == 0) return (PFN_vkVoidFunction)vkGetInstanceProcAddr;
    if (strcmp(name, "vkGetDeviceProcAddr") == 0) {
        if (instance) native_device_proc = (PFN_vkGetDeviceProcAddr)real;
        return (PFN_vkVoidFunction)hooked_device_proc;
    }
    if (instance && strcmp(name, "vkCreateDevice") == 0) {
#define RESOLVE(symbol) PFN_##symbol symbol = (PFN_##symbol)native_proc(instance, #symbol)
        RESOLVE(vkGetDeviceProcAddr);
        RESOLVE(vkGetPhysicalDeviceProperties);
        RESOLVE(vkGetPhysicalDeviceQueueFamilyProperties);
        RESOLVE(vkQueueSubmit);
        RESOLVE(vkResetFences);
        RESOLVE(vkDestroyFence);
        RESOLVE(vkBeginCommandBuffer);
#undef RESOLVE
        if (!vkGetDeviceProcAddr || !vkGetPhysicalDeviceProperties || !vkGetPhysicalDeviceQueueFamilyProperties ||
            !vkQueueSubmit || !vkResetFences || !vkDestroyFence || !vkBeginCommandBuffer)
            return real;
        native_device_proc = vkGetDeviceProcAddr;
        native_properties = vkGetPhysicalDeviceProperties;
        /* OPAQUE DIAGNOSTIC BEGIN */
        native_features = (PFN_vkGetPhysicalDeviceFeatures)native_proc(instance, "vkGetPhysicalDeviceFeatures");
        /* OPAQUE DIAGNOSTIC END */
        native_families = vkGetPhysicalDeviceQueueFamilyProperties;
        native_submit = vkQueueSubmit;
        native_reset_fences = vkResetFences;
        native_destroy_fence = vkDestroyFence;
        native_begin = vkBeginCommandBuffer;
        native_create_device = (PFN_vkCreateDevice)real;
        return (PFN_vkVoidFunction)hooked_create_device;
    }
    if (!native_create_device) return real; /* No tracked devices, nothing to hook. */
#define HOOK(symbol, function) if (strcmp(name, #symbol) == 0) return (PFN_vkVoidFunction)function
    HOOK(vkQueueSubmit, hooked_submit);
    HOOK(vkResetFences, hooked_reset_fences);
    HOOK(vkDestroyFence, hooked_destroy_fence);
    HOOK(vkDestroyDevice, hooked_destroy_device);
    HOOK(vkCreateCommandPool, hooked_create_pool);
    HOOK(vkDestroyCommandPool, hooked_destroy_pool);
    HOOK(vkAllocateCommandBuffers, hooked_allocate);
    HOOK(vkFreeCommandBuffers, hooked_free);
    HOOK(vkBeginCommandBuffer, hooked_begin);
#undef HOOK
    return real;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL hooked_device_proc(VkDevice device, const char *name)
{
    return intercept(VK_NULL_HANDLE, name, native_device_proc(device, name));
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance instance, const char *name)
{
    return native_proc ? intercept(instance, name, native_proc(instance, name)) : NULL;
}
