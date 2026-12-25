#ifndef SHIP_GAME_RACE_ENTRY_H
#define SHIP_GAME_RACE_ENTRY_H
#include "game_main.h"

/* Capture the user choices before the roster is generated, then add the
 * effective track/class and options at the line. A restart keeps its grid. */
void ship_race_demo_capture(const ShipGame *game, LinkRaceSetup *setup);
void ship_race_demo_line(const ShipGame *game, LinkRaceSetup *setup);
/* Direct tapes omit menu history. Preserve the native loading epoch
 * (20 PAL fields): absolute race time also drives visual animation. */
enum { SHIP_DIRECT_RACE_CLOCK_MS = 20 * 20 };
/* Restore a recorded grid or capture its seeds before the first reset. */
void ship_race_demo_prepare(ShipGame *game, LinkRaceSetup *take, const LinkRaceSetup *use, bool capture);
/* Select before the normal frontend exit; restore progress after session reset. */
void ship_race_demo_select(ShipGame *game, const LinkRaceSetup *setup);
void ship_race_demo_progress(ShipGame *game, const LinkRaceSetup *setup);
#endif
