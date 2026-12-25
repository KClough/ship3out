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

/* The first two updates share the loading queue's warm-up. Model that
 * cadence explicitly, not by waiting for a display page to become free. */
static inline unsigned ship_race_interval(unsigned update, bool early)
{
    return update == 0 || (update == 1 && early) ? 1 : 2;
}

/* Device-free timeline. Ticks use the host protocol's rational PAL units;
 * game timers count 20 ms per input field, not elapsed wall milliseconds.
 * The epoch and fractional phase are imported once at a line or resume.
 * A substep tied with an input deadline sees that field's new report. */
typedef struct {
    uint64_t now, next_field;
    uint32_t phase, milliseconds, polls;
    bool active, shadow, early;
} ShipRaceClock;

static inline uint64_t ship_race_field_ticks(uint32_t *phase)
{
    const uint64_t numerator = PSX_FRAME_PAL_NUM + *phase;
    *phase = numerator % PSX_FRAME_PAL_DEN;
    return numerator / PSX_FRAME_PAL_DEN;
}

/* Plan the complete PAL interval before presentation starts. Rendering may
 * consume its first field for the audio commit, but cannot extend the tick. */
static inline uint64_t ship_race_pal_end(const ShipRaceClock *clock, unsigned update)
{
    uint32_t phase = clock->phase;
    return clock->next_field + (ship_race_interval(update, clock->early) == 2 ? ship_race_field_ticks(&phase) : 0);
}

static inline void ship_race_clock_advance(ShipRaceClock *clock, uint64_t deadline)
{
    while (clock->next_field <= deadline) {
        clock->next_field += ship_race_field_ticks(&clock->phase);
        clock->milliseconds += 20;
        ++clock->polls;
    }
    clock->now = deadline;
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
