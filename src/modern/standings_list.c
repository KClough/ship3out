/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "league_standings.h"
#include "racer_effects.h"
#include "ship_abort.h"
#include <string.h>
int32_t ship_standings_list(const ShipMenuText *menu, const Standing table[15], const Racer *racers, int32_t first,
                            int32_t last, int32_t row, int32_t points_column, int32_t name_column)
{
    for (int32_t i = first; i < last; ++i, ++row) {
        if (i < 0 || i > 14 || row < 0 || row > 15)
            abort();
        const Standing *entry = &table[i];
        if (entry->ship > 14 || !memchr(entry->name, 0, sizeof entry->name))
            abort();
        const int32_t mode = ship_racer_type_zero(racers, entry->ship) ? 18 : 15;
        ship_text_signed(menu->text, entry->points, menu->columns[points_column], menu->rows[row], mode, 2,
                         menu->link_mode);
        ship_text_string(menu->text, (const uint8_t *)entry->name, menu->columns[name_column], menu->rows[row],
                         mode, menu->link_mode, menu->font_override);
    }
    return row;
}
