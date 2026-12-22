#ifndef SHIP_FRONTEND_PSX_H
#define SHIP_FRONTEND_PSX_H

#include "game_main.h"

static inline bool psx_controller_page(int screen)
{
    return screen == 14 || screen == 15 || screen == 21;
}

void ship_game_frontend_set_language(ShipGame *game, unsigned row);
void ship_game_frontend_setup_pages(ShipGame *game);
bool ship_game_frontend_adjust(ShipGame *game, int step, bool confirm);
void ship_game_frontend_draw_values(ShipGame *game, ShipExtendedTextRenderer *text);

#endif
