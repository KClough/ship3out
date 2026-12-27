/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_NOTIFY_H
#define SHIP_GAME_RACE_NOTIFY_H
#include "game_main.h"
#include "expanding_burst.h"

/* The weapon records are stable until the next view. Only the plasma
 * notify has per-visit inputs that cannot be read back from its record. */
typedef struct {
    ShipBurstStep bursts[30]; /* only active plasma slots are written/read */
    int32_t flash;
} ShipNotifyVisit;

void ship_game_race_update_notifies(ShipGame *, ShipNotifyVisit *);
void ship_game_race_draw_notifies(ShipGame *, const ShipNotifyVisit *);
#endif
