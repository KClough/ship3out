/* Private ABI between the renderer and its optional Vulkan loader adapter.
 * Keep this header independent of SDL and Vulkan. */
#ifndef WIPE_R_PROFILE_VK_H
#define WIPE_R_PROFILE_VK_H
#include <stdint.h>

/* OPAQUE DIAGNOSTIC BEGIN */
#include "r_opaque_profile.h"
enum { R_VK_STAGES = 6, R_VK_OPAQUE_STAGE = 1, R_VK_ABI = 5 };
/* OPAQUE DIAGNOSTIC END */
typedef struct {
    uint64_t frame, dropped;
    double total_ms, ms[R_VK_STAGES];
    int ready, supported;
    char reason[128];
    /* OPAQUE DIAGNOSTIC BEGIN */
    ROpaqueProfile opaque;
    /* OPAQUE DIAGNOSTIC END */
} RVkResult;

typedef struct {
    unsigned abi;
    /* Wrap the native vkGetInstanceProcAddr SDL resolved, before SDL loads
     * this adapter as its Vulkan library. */
    int (*load)(void (*instance_proc)(void));
    void *(*begin)(uint64_t frame, unsigned queries, void **context, RVkResult *result);
    void (*stage)(void *recording, unsigned stage);
    void (*end)(void *recording);
    void (*cancel)(void *recording);
    void (*poll)(void *context, RVkResult *result);
    /* OPAQUE DIAGNOSTIC BEGIN */
    void (*set_opaque_mode)(ROpaqueMode mode);
    void *(*begin_opaque)(uint64_t frame, unsigned queries, unsigned groups, void **context,
                          RVkResult *result, ROpaqueMode *active);
    void (*opaque_group)(void *recording, ROpaqueGroup group);
    void (*opaque_view_area)(void *recording, uint64_t area);
    /* OPAQUE DIAGNOSTIC END */
} RVkProfileAPI;
#endif
