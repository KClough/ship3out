/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "records_screen.h"
#include "bios_libc.h"
#include "ship_abort.h"
#include <string.h>
extern const char format_name[], format_triple[];
extern const char medal_labels[4][32];
static void bounded(const void *text, size_t size)
{
    if (!memchr(text, 0, size))
        abort();
}
static void record(const ShipMenuText *menu, const RecordEntry *entry, int32_t row)
{
    const int32_t x = menu->columns[0], y = menu->rows[row];
    bounded(entry->name, sizeof entry->name);
    const int32_t end = ship_text_race_time(menu->text, (int32_t)entry->time, x, y, 0x12, 0x12, menu->link_mode);
    ship_text_string(menu->text, entry->name, end + 48, y, 0x12, menu->link_mode, menu->font_override);
}
void ship_records_screen(const ShipMenuText *menu, ShipExtendedTextRenderer *extended, int32_t shade,
                         const RosterEntry *setup, int32_t game_mode, uint8_t medal, const char speed_classes[8][8],
                         const PlayerProfile *profile, const ShipResultNotes *notes)
{
    /* Wide enough for every bounded argument, so the 64-byte check runs after formatting. */
    char text[8 + 32 + 64 + 3];
    const int32_t speed = (int8_t)setup->speed_class, track = setup->track_id - 1, split = game_mode == 1;
    if (speed < 0 || speed > 3 || track < 0 || track > 21)
        abort();
    bounded(speed_classes[speed], 8);
    if (medal != 0 && game_mode != 1) {
        if (medal > 3)
            abort();
        bounded(menu->messages[278], 64);
        ship_bios_sprintf(text, format_triple, speed_classes[speed], medal_labels[medal],
                          (const char *)menu->messages[278]);
    } else {
        ship_bios_sprintf(text, format_name, speed_classes[speed]);
    }
    if (strlen(text) >= 64)
        abort();
    ship_text_string(menu->text, (const uint8_t *)text, menu->columns[0], menu->rows[1], 15, menu->link_mode,
                     menu->font_override);
    ship_menu_message(menu, 0x106, menu->columns[0], menu->rows[3], 15);
    record(menu, &profile->records[split][track][0][speed], 4);
    ship_menu_message(menu, 0x105, menu->columns[0], menu->rows[5], 15);
    record(menu, &profile->records[split][track][1][speed], 6);
    int32_t row = 9;
    if (notes->shown) {
        if (notes->first)
            ship_text_extended_string(extended, notes->first, menu->columns[0], menu->rows[row++], 16, 0, shade);
        if (notes->second)
            ship_text_extended_string(extended, notes->second, menu->columns[0], menu->rows[row], 16, 0, shade);
    }
}
