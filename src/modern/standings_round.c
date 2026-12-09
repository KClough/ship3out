/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "league_standings.h"
void ship_standings_round(const ShipMenuText *menu, const Standing table[15], const Racer *racers, int32_t first,
                          int32_t last)
{
    ship_menu_message(menu, 0x101, menu->columns[0], menu->rows[1], 15);
    ship_standings_list(menu, table, racers, first, last, 3, 0, 2);
}
