#pragma once

#if defined(SHIP_DS3D) && !defined(DS_TIMING_READOUT)
#define DS_DASHBOARD
#include <stdbool.h>
#include <stdint.h>

struct ShipGame;
void dashboard_init(uint16_t *tiles, uint16_t *map, uint16_t *palette);
void dashboard_loading(const char *stage, unsigned step);
void dashboard_menu(const struct ShipGame *game);
void dashboard_grid(const struct ShipGame *game);
void dashboard_race(const struct ShipGame *game, bool paused);
#endif
