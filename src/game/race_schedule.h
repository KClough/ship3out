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

/* Plan the whole PAL interval before a device can yield in its first field. */
static inline uint64_t ship_race_pal_end(const ShipRaceClock *clock, unsigned update)
{
    uint32_t phase = clock->phase;
    return clock->next_field + (ship_race_interval(update, clock->early) == 2 ? ship_race_field_ticks(&phase) : 0);
}

#ifndef SHIP_PSX
struct ShipGame;
typedef void (*ShipRaceBoundary)(struct ShipGame *, uint64_t at, unsigned early);
typedef struct {
    uint64_t audio_at, pal_end;
    unsigned early;
    ShipRaceBoundary boundary;
    bool pause_menu, fast_menu;
} ShipRaceCommit;

/* A fixed step commits in place. Stock PAL normally crosses one field
 * before audio and completes on the second. Early tapes can put the
 * first two commits in the same field. Legacy mode has no native deadline. */
static inline ShipRaceCommit ship_race_plan(const ShipRaceClock *clock, unsigned update,
                                           bool fixed, unsigned early, ShipRaceBoundary boundary)
{
    ShipRaceCommit plan = {.early = update == 1 ? early : LINK_EARLY_NONE};
    if (!fixed) {
        plan.boundary = boundary;
        if (clock->active || clock->shadow) plan.pal_end = ship_race_pal_end(clock, update);
    }
    if (clock->active)
        plan.audio_at = fixed || plan.early == LINK_EARLY_SAME ? clock->now : clock->next_field;
    return plan;
}
#endif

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

/* The transport may wake for a device field before the next simulation
 * step. Zero means ordinary field pacing; one requests immediate resume. */
static inline uint32_t ship_race_wake_delay(const ShipRaceSchedule *schedule, bool busy, bool published,
                                            uint64_t now, uint64_t next_field)
{
    if (busy) return 1;
    if (!schedule->deadline && !published) return 0;
    const uint64_t next = schedule->deadline && schedule->deadline < next_field ?
                          schedule->deadline : next_field;
    return next > now ? (uint32_t)(next - now) : 1;
}
#endif
