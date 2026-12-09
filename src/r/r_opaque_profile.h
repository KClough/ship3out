/* OPAQUE DIAGNOSTIC BEGIN: shared capture data and Vulkan adapter ABI. */
#ifndef WIPE_R_OPAQUE_PROFILE_H
#define WIPE_R_OPAQUE_PROFILE_H
#include <stdint.h>

typedef enum {
    R_OPAQUE_CLEAR, R_OPAQUE_REAR_OVERLAYS, R_OPAQUE_SKY, R_OPAQUE_TRACK,
    R_OPAQUE_MODELS, R_OPAQUE_TRANSIENTS, R_OPAQUE_GROUPS,
    R_COVER_VIEW_TRACK, R_COVER_VIEW_WORLD, R_COVER_SKY_TOTAL, R_COVER_SKY_TRACK, R_COVER_SKY_WORLD, R_COVER_END,
} ROpaqueGroup;

enum { R_COVER_METRICS = R_COVER_END - R_COVER_VIEW_TRACK };
typedef enum { R_OPAQUE_OFF, R_OPAQUE_TIMINGS, R_OPAQUE_COUNTERS, R_OPAQUE_COVERAGE } ROpaqueMode;

typedef struct {
    double ms[R_OPAQUE_GROUPS];
    uint64_t vertex[R_OPAQUE_GROUPS], fragment[R_OPAQUE_GROUPS];
    uint64_t view_area, coverage[R_COVER_METRICS];
    int covered;
    int timed, counted;
} ROpaqueProfile;
#endif
/* OPAQUE DIAGNOSTIC END */
