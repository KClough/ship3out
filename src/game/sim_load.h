/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_SIM_LOAD_H
#define SHIP_GAME_SIM_LOAD_H
#include "game_main.h"

/* Load the selected race after demo progression, before installing the
 * recorded start seeds and restarting the grid. No devices are polled. */
void ship_sim_load(ShipGame *game);
#endif
