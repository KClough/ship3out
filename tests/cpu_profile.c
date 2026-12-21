#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

static uint64_t now;
static int profile_clock_gettime(clockid_t clock, struct timespec *out)
{
    assert(clock == CLOCK_MONOTONIC);
    *out = (struct timespec){.tv_sec = now / 1000000000, .tv_nsec = now % 1000000000};
    return 0;
}
#define clock_gettime profile_clock_gettime
#include "game/cpu_profile.h"
#undef clock_gettime

ShipCpuProfile ship_cpu_profile;

int main(void)
{
    LinkCpuProfile reply = {0};
    now = 100;
    ship_cpu_begin(true);
    now = 110;
    ship_cpu_enter(SHIP_CPU_GAME);
    now = 130;
    ship_cpu_enter(SHIP_CPU_GRAPHICS);
    now = 140;
    ShipCpuPhase before_raster = ship_cpu_enter(SHIP_CPU_RASTER);
    now = 150;
    ship_cpu_enter(before_raster);
    now = 170;
    ship_cpu_yield();
    now = 180;
    ship_cpu_finish(&reply);
    assert(reply.samples == 1 && reply.game_ns == 20 && reply.graphics_ns == 30 &&
           reply.raster_ns == 10 && reply.reply_ns == 20);

    /* A render scope resumes after an arbitrarily long host-side pause. */
    now = 1000000000;
    ship_cpu_begin(true);
    now += 5;
    ship_cpu_enter(ship_cpu_profile.game_phase);
    now += 20;
    ship_cpu_record(now, 10);
    now += 20;
    ship_cpu_enter(SHIP_CPU_GAME);
    now += 15;
    ship_cpu_yield();
    now += 5;
    ship_cpu_finish(&reply);
    assert(reply.samples == 1 && reply.graphics_ns == 30 && reply.scene_ns == 10 &&
           reply.game_ns == 15 && reply.reply_ns == 10);

    /* Disabling while suspended must preserve the phase for a later resume. */
    ship_cpu_begin(false);
    ship_cpu_enter(ship_cpu_profile.game_phase);
    ship_cpu_enter(SHIP_CPU_PHYSICS);
    now += 5000000000ull;
    ship_cpu_yield();
    reply = (LinkCpuProfile){0};
    ship_cpu_finish(&reply);
    assert(reply.samples == 0 && reply.physics_ns == 0);
    ship_cpu_begin(true);
    ship_cpu_enter(ship_cpu_profile.game_phase);
    now += 123;
    ship_cpu_yield();
    ship_cpu_finish(&reply);
    assert(reply.samples == 1 && reply.physics_ns == 123 && reply.reply_ns == 0);

    /* A simulation visit nested in draw preparation may itself record data. */
    ship_cpu_begin(true);
    ship_cpu_enter(SHIP_CPU_GRAPHICS);
    now += 8;
    ShipCpuPhase outer = ship_cpu_enter(SHIP_CPU_VISIT);
    now += 30;
    ship_cpu_record(now, 4);
    ship_cpu_enter(outer);
    now += 5;
    ship_cpu_finish(&reply);
    assert(reply.graphics_ns == 13 && reply.visit_ns == 26 && reply.scene_ns == 4);

    ship_cpu_begin(true);
    ship_cpu_enter(SHIP_CPU_GAME);
    now += (uint64_t)UINT32_MAX + 10;
    ship_cpu_yield();
    ship_cpu_finish(&reply);
    assert(reply.game_ns == UINT32_MAX && reply.physics_ns == 0);
    puts("CPU profile: exclusive stages, coroutine pause, off/on and saturation pass");
    return 0;
}
