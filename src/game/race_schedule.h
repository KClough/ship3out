/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_SCHEDULE_H
#define SHIP_GAME_RACE_SCHEDULE_H
#include <stdint.h>
#include "wipe/link.h"
#include "wipe/pal.h"

/* Original presentation retires the first picture before the next VBlank
 * checks its barrier, letting update three begin one field sooner. */
static inline bool ship_race_early_flip(uint32_t flags)
{
    return (flags & LINK_SETTINGS_GAME_MENU) &&
           (!(flags & LINK_SETTINGS_PRESENTATION) || (flags & LINK_SETTINGS_PRESENTATION_ORIGINAL));
}

/* Deadline of the next simulation step in PAL CPU clocks. No device,
 * wait, or assumption that a frame is presented between steps. */
typedef struct {
    uint64_t deadline;
    uint32_t remainder;
    unsigned steps;
} ShipRaceSchedule;

static inline void ship_race_schedule_advance(ShipRaceSchedule *s)
{
    const uint64_t numerator = 2 * PSX_FRAME_PAL_NUM + s->remainder;
    const uint32_t denominator = s->steps * PSX_FRAME_PAL_DEN;
    s->deadline += numerator / denominator;
    s->remainder = numerator % denominator;
}

/* Latch changes only at PAL update boundaries. A slower host does not
 * reset the phase: every outstanding input step still has to run. */
static inline void ship_race_schedule_begin(ShipRaceSchedule *s, uint64_t now, unsigned steps)
{
    if (!s->deadline || steps != s->steps)
        *s = (ShipRaceSchedule){.deadline = now, .steps = steps};
    ship_race_schedule_advance(s);
}
#endif
