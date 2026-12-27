/* Native application only. The simulator and PSX do not link this adapter.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_COMPAT_H
#define SHIP_GAME_RACE_COMPAT_H
#include "game_main.h"
#include "pal.h"

/* Race entry, a resume or a practice takeover can occur between fields.
 * Import the bus phase and the reports already waiting in the menu ring
 * once. After handoff, device work must not move a simulation deadline. */
static inline ShipRaceClock ship_race_compat_epoch(const ShipControllerPoll *poll)
{
    const ShipPsyzClock *bus = ship_psyz_clock();
    ShipRaceClock clock = {
        .now = bus->ticks, .next_field = bus->next_field, .phase = ship_psyz_field_phase(),
        .milliseconds = (uint32_t)poll->clock,
        .polls = (poll->write_index - poll->read_index) & 15,
    };
    ship_race_field_ticks(&clock.phase);
    return clock;
}

/* An IRQ can run past a deadline. The next integration still uses the
 * planned time; late devices need no further service for this deadline. */
static inline void ship_race_compat_until(uint64_t deadline)
{
    if (ship_psyz_clock()->ticks < deadline) ship_psyz_advance_to(deadline);
}

/* Setup, line holds and older recordings explicitly wait on the bus. */
static inline void ship_race_compat_field(void)
{
    ship_psyz_advance_to(ship_psyz_clock()->next_field);
}

/* Retail normally crosses one field before the first draw (800eea44).
 * A recorded early second update either shares the first field or retires
 * DMA before the next flip barrier. Neither changes an active race clock. */
static inline void ship_race_compat_commit(ShipGame *game, uint64_t at, unsigned early)
{
    const bool original = ship_race_early_flip(game->port_settings.values.flags);
    if (early != LINK_EARLY_NONE) ship_psyz_gpu_finish_in_field();
    if (early == LINK_EARLY_SAME) return;
    if (game->race_clock.active) ship_race_compat_until(at);
    else ship_race_compat_field();
    if (original) ship_psyz_gpu_finish_in_field();
}

/* A substep is a scheduler yield. A field is a device arrival, stamped
 * before the SDK poll even if it interrupted a later scheduled step. */
static inline uint64_t ship_race_compat_stamp(const ShipRaceClock *clock, bool substep)
{
    return substep && clock->active ? clock->now : ship_psyz_clock()->ticks;
}

/* Only legacy step tapes take their first deadline from virtual hardware. */
static inline uint64_t ship_race_compat_step_epoch(const ShipRaceClock *clock)
{
    return clock->active ? clock->now : ship_psyz_clock()->ticks;
}
#endif
