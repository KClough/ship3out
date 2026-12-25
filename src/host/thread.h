#ifndef SHIP_HOST_THREAD_H
#define SHIP_HOST_THREAD_H

#include "machine.h"
#include "../host_input.h"
#include "../link_pipe.h"

/* G as a thread of this process; the window owns this and frees it. */
struct MachineThread {
    SDL_Thread *handle;
    LinkPipe *pipe;
    char *argv[7];
    char exe[1024], dither[8];
    bool quiet, profile_overlap;
    int status;
    SDL_AtomicInt finished;
    /* Published before writing the request, consumed after reading it.
     * The pipe lock orders both accesses; only the profiler polls started. */
    uint64_t not_before_ns;
    SDL_AtomicInt started;
    /* Only the gamepad part of a live Reduced sample can be taken off
     * the window thread. The route and open devices live through reply. */
    HostInputs gamepads;
    unsigned ports;
    uint32_t pad;
    LinkControllers controllers;
};

#endif
