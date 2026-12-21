#ifndef SHIP_GAME_CPU_PROFILE_H
#define SHIP_GAME_CPU_PROFILE_H

#include "wipe/link.h"
#include <stdbool.h>
#include <string.h>
#include <time.h>
#ifdef SHIP_PSX
#include <libetc.h>
#endif

/* Active service elapsed time, not CPU utilization. Only G's machine thread
 * changes this state. Raster helpers are included in their caller's elapsed
 * raster phase, never added a second time as parallel CPU work. */
typedef enum {
    SHIP_CPU_GAME, SHIP_CPU_PHYSICS, SHIP_CPU_GRAPHICS, SHIP_CPU_RASTER,
    SHIP_CPU_SCENE, SHIP_CPU_AUDIO, SHIP_CPU_REPLY, SHIP_CPU_VISIT, SHIP_CPU_PHASES,
} ShipCpuPhase;

typedef struct {
    bool enabled;
    ShipCpuPhase phase, game_phase;
    uint64_t last, ns[SHIP_CPU_PHASES];
} ShipCpuProfile;

/* Owned by the game's scene recorder, also in Classic-only runs. */
extern ShipCpuProfile ship_cpu_profile;

static inline uint64_t ship_cpu_now(void)
{
#ifdef SHIP_PSX
    return (uint32_t)VSync(-1) * UINT64_C(20000000);
#else
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
#endif
}

static inline ShipCpuPhase ship_cpu_enter(ShipCpuPhase phase)
{
    const ShipCpuPhase previous = ship_cpu_profile.phase;
    if (ship_cpu_profile.enabled && phase != previous) {
        const uint64_t now = ship_cpu_now();
        ship_cpu_profile.ns[previous] += now - ship_cpu_profile.last;
        ship_cpu_profile.last = now;
    }
    ship_cpu_profile.phase = phase;
    return previous;
}

static inline void ship_cpu_begin(bool enabled)
{
    ship_cpu_profile.enabled = enabled;
    ship_cpu_profile.phase = SHIP_CPU_REPLY;
    if (enabled) {
        memset(ship_cpu_profile.ns, 0, sizeof ship_cpu_profile.ns);
        ship_cpu_profile.last = ship_cpu_now();
    }
}

/* A suspended draw/SDK scope can span any number of asks, including turning
 * profiling off and back on. Preserve its phase, not its wall-clock stamp. */
static inline void ship_cpu_yield(void)
{
    ship_cpu_profile.game_phase = ship_cpu_profile.phase;
    ship_cpu_enter(SHIP_CPU_REPLY);
}

/* Existing recorder leaf measurements never yield or nest. Charge their
 * measured interval to recording instead of the enclosing game/draw phase. */
static inline void ship_cpu_record(uint64_t now, uint64_t elapsed)
{
    if (!ship_cpu_profile.enabled) return;
    ship_cpu_profile.ns[ship_cpu_profile.phase] += now - ship_cpu_profile.last;
    ship_cpu_profile.ns[ship_cpu_profile.phase] -= elapsed;
    ship_cpu_profile.ns[SHIP_CPU_SCENE] += elapsed;
    ship_cpu_profile.last = now;
}

static inline void ship_cpu_finish(LinkCpuProfile *out)
{
    if (!ship_cpu_profile.enabled) return;
    ship_cpu_profile.ns[ship_cpu_profile.phase] += ship_cpu_now() - ship_cpu_profile.last;
    uint32_t values[SHIP_CPU_PHASES];
    for (unsigned i = 0; i < SHIP_CPU_PHASES; ++i)
        values[i] = ship_cpu_profile.ns[i] > UINT32_MAX ? UINT32_MAX : (uint32_t)ship_cpu_profile.ns[i];
    *out = (LinkCpuProfile){
        .samples = 1,
        .game_ns = values[SHIP_CPU_GAME], .physics_ns = values[SHIP_CPU_PHYSICS],
        .graphics_ns = values[SHIP_CPU_GRAPHICS], .raster_ns = values[SHIP_CPU_RASTER],
        .visit_ns = values[SHIP_CPU_VISIT],
        .scene_ns = values[SHIP_CPU_SCENE],
        .audio_ns = values[SHIP_CPU_AUDIO], .reply_ns = values[SHIP_CPU_REPLY],
    };
    ship_cpu_profile.enabled = false;
}

#endif
