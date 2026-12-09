#ifndef SHIP_MODERN_RACE_ENTRY_H
#define SHIP_MODERN_RACE_ENTRY_H
#include "game_main.h"

/* Capture the user choices before the roster is generated, then add the
 * effective track/class and options at the line. A restart keeps its grid. */
void ship_race_demo_capture(const ShipGame *game, LinkRaceSetup *setup);
void ship_race_demo_line(const ShipGame *game, LinkRaceSetup *setup);
/* Seed the normal restart (or record the seeds it will use). */
void ship_race_demo_seeds(ShipGame *game, LinkRaceSetup *take, const LinkRaceSetup *use);
/* Each independently playable attempt starts with fresh track pulses. */
void ship_race_demo_reset_pulses(ShipGame *game);
/* Select before the normal frontend exit; restore progress after session reset. */
void ship_race_demo_select(ShipGame *game, const LinkRaceSetup *setup);
void ship_race_demo_progress(ShipGame *game, const LinkRaceSetup *setup);
#endif
