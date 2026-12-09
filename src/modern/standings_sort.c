/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "league_standings.h"
#include "bios_libc.h"
#include "ship_abort.h"
#include <string.h>
void ship_standings_sort(Standing table[15], int32_t saved[15], uint8_t scores[15], const Ship *ships,
                         const char (*names)[9])
{
    int32_t slot = 0, best_index = 0;
    for (int32_t i = 0; i < 15; ++i)
        saved[i] = scores[i];
    for (int32_t k = 0; k < 15; ++k) {
        if (!ships[k].grid_participant)
            continue;
        Standing *entry = &table[slot++];
        int32_t best = -1;
        for (int32_t j = 0; j < 15; ++j) {
            const int32_t score = scores[j];
            if (!ships[j].grid_participant || score == 0xfe || score < best)
                continue;
            if (!memchr(names[j], 0, sizeof names[j]))
                abort(); /* retail reads on into the next name */
            if (score > best || ship_bios_strcmp(entry->name, names[j]) > 0) {
                best_index = j;
                best = score;
                strcpy(entry->name, names[j]);
            }
        }
        entry->points = scores[best_index];
        scores[best_index] = 0xfe;
        entry->ship = best_index;
    }
    for (int32_t i = 0; i < 15; ++i)
        scores[i] = (uint8_t)saved[i];
}
