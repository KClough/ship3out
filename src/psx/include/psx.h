#ifndef SHIP_PSX_H
#define SHIP_PSX_H

#include "game_main.h"

/* Fixed-address services and the console's one game instance. */
extern ShipGame game;
long ChangeClearRCnt(long counter, long clear);
bool psx_load_banks(ShipGame *game);
void psx_music_init(ShipGame *game);

#endif
