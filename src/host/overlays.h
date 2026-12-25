#ifndef SHIP_HOST_OVERLAYS_H
#define SHIP_HOST_OVERLAYS_H

#include "turn.h"

void host_overlays(Host *host, const HostTurn *turn, int cell_count, const SDL_FRect *panes, const SDL_FRect *cells,
                   const bool *shown, bool r_drawn);

#endif
