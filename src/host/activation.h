#ifndef SHIP_HOST_ACTIVATION_H
#define SHIP_HOST_ACTIVATION_H

#include "../cli.h"
#include "wipe/platform.h"
#include <SDL3/SDL.h>

#if defined(SHIP_RELEASE) && defined(SHIP_PROCESSES)
void host_release_instance(void);
#endif
#ifndef __EMSCRIPTEN__
int host_claim_instance(const Cli *cli);
void ship_poll_activation(SDL_Window *window);
#endif

#endif
