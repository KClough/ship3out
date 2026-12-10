/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "league_standings.h"
#include "bios_libc.h"
#include "racer_effects.h"
#include <stddef.h>
#include "ship_abort.h"
#include <string.h>
extern const char format_round_at[], format_name[], format_name_pair[];
/* Retail sprintfs into a 40-byte stack buffer; the inputs are bounded first
 * so the wider native buffer cannot overflow before the length check. */
static void draw(const ShipMenuText *menu, const char *text, int32_t row, int32_t mode)
{
    if (strlen(text) >= 40 || row < 0 || row > 15)
        abort();
    ship_text_string(menu->text, (const uint8_t *)text, menu->columns[0], menu->rows[row], mode, menu->link_mode,
                     menu->font_override);
}
static void bounded(const char *text, size_t size)
{
    if (!memchr(text, 0, size))
        abort();
}
void ship_standings_championship(const ShipMenuText *menu, const Standing table[15], const Racer *racers,
                                 const Ship *ships, const RosterEntry *setup, const uint8_t *league, uint8_t rounds,
                                 const char tracks[4][8][64], PlayerProfile *profile, int32_t first, int32_t last)
{
    char text[160];
    ship_menu_message(menu, 0x102, menu->columns[0], menu->rows[1], 15);
    const int32_t row = ship_standings_list(menu, table, racers, first, last, 3, 0, 2) + 1;
    const int32_t count = setup->entrant_count, class = setup->track_group, round = league[0xa5] + rounds;
    if (last != count)
        return;
    if (league[0xa6] >= round + 1) {
        if (class < 0 || class > 3 || round + 1 > 7)
            abort();
        bounded(tracks[class][round + 1], 64);
        ship_bios_sprintf(text, format_round_at, rounds + 2, tracks[class][round + 1]);
        draw(menu, text, row, 15);
        return;
    }
    if (table[0].points == table[1].points) {
        bounded((const char *)menu->messages[307], 40);
        ship_bios_sprintf(text, format_name, (const char *)menu->messages[307]);
    } else {
        bounded((const char *)menu->messages[264], 40);
        bounded(table[0].name, sizeof table[0].name);
        ship_bios_sprintf(text, format_name_pair, (const char *)menu->messages[264], table[0].name);
    }
    draw(menu, text, row, 18);

    for (int32_t i = 0; i < count; ++i) {
        if (i > 14 || table[i].ship > 14)
            abort();
        const Standing *entry = &table[i];
        if (!ship_racer_type_zero(racers, entry->ship))
            continue;
        const int32_t speed = (int8_t)setup->speed_class;
        if (class < 0 || class > 3 || speed < 0 || speed > 3)
            abort();
        BestRound *best = &profile->best[class][speed];
        int32_t better = 0;
        if (entry->points == (rounds + 1) * 10) {
            if (best->points != entry->points) {
                better = 1;
            } else if (best->time > ships[entry->ship].completed_lap_time) {
                best->time = ships[entry->ship].completed_lap_time;
                better = 1;
            }
        } else if (best->points < entry->points) {
            better = 1;
        }
        if (better) {
            if (rounds > 7)
                abort();
            for (int32_t t = 0; t <= rounds; ++t)
                best->rounds[t] = league[0x2d + entry->ship * 8 + t];
            best->points = (uint8_t)entry->points;
            bounded(entry->name, sizeof best->name);
            strcpy(best->name, entry->name);
        }
        break;
    }

    int32_t tied = 1;
    for (; tied < count; ++tied) {
        if (tied > 14)
            abort();
        if (table[tied].points != table[tied - 1].points)
            break;
    }
    for (int32_t i = 0; i < tied; ++i) {
        if (table[i].ship > 14)
            abort();
        if (!ship_racer_type_zero(racers, table[i].ship) || (int8_t)setup->speed_class >= 3)
            continue;
        const int64_t at = (int64_t)offsetof(PlayerProfile, trial_unlocks) + ((int8_t)setup->speed_class + 1) * 9 + class * 36;
        if (at < 0 || at >= (int64_t)sizeof *profile)
            abort();
        ((uint8_t *)profile)[at] = 1;
    }
}
