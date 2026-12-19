/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_SIM_START_H
#define SHIP_GAME_SIM_START_H
#include "wipe/link.h"

/* Local, same-build handoff for menu tapes. Contains only the selection,
 * initial seeds, input offset and clock epoch, never commands or results. */
typedef struct {
    LinkRaceSetup setup;
    int32_t clock;
    uint32_t bios_seed;
    uint32_t input_words;
} ShipSimStart;
#endif
