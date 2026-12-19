/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_SIM_BOOT_H
#define SHIP_GAME_SIM_BOOT_H
#include "game_main.h"

/* Owns the resident game data and math context, not the devices or menu.
 * Apply the recording's original settings before selecting its race. */
bool ship_sim_open(ShipGame *game, const char *assets, ShipDisc *image);
void ship_sim_close(ShipGame *game);

/* Snapshot the persistent prefix and clear the previous view assignment. */
void ship_game_roster_begin(ShipGame *game);
/* Race allocations outside the heaps, also owned on direct simulation exit. */
void ship_game_race_data_release(ShipGame *game);
#endif
