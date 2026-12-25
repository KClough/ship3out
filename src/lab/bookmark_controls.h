#ifndef SHIP_LAB_BOOKMARK_CONTROLS_H
#define SHIP_LAB_BOOKMARK_CONTROLS_H

#include "../host/turn.h"

bool bookmark_input(Host *host, const HostTurn *turn, const SDL_Event *event);
void bookmark_commands(Host *host, const HostTurn *turn);
void bookmark_overlay(const Host *host, SDL_FRect pane);

#endif
