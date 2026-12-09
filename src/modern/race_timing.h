/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACE_TIMING_H
#define SHIP_MODERN_RACE_TIMING_H
#include "controller.h"
#include "countdown_state.h"
#include "lap_slot.h"
#include "racer.h"
#include "ship.h"
#include "game/section_marker.h"

/* 8010d808's live state, not a serialized overlay on retail RAM. All racer,
 * ship and per-racer arrays cover 15 entries. Route positions are indexed
 * by Section.route; marker count is separate from the ranking/disabled counts.
 * Handler identities are the caller's actual native player/rescue/AI entries;
 * this function compares but never calls them. */
typedef struct {
    ShipControllerPoll *poll;
    ShipFrame *frame;
    Gte *gte;
    const CountdownState *countdown;
    Racer *racers;
    const LapSlot *positions;
    size_t position_count;
    SectionMarker *markers;
    const int16_t *order;
    const int32_t *wrecks;
    int32_t *energy_target, *energy_display, *timers;
    uint8_t *tallies; /* 30 bytes: the two 15-racer lanes */
    void (*player_handler)(), (*rescue_handler)(), (*ai_handler)();
    int32_t clock, previous_clock, ticks, delta, auxiliary_clock, pulse_clock;
    int32_t speed_scale, viewed, selected, phase;
    /* PAL 2X-8X, else NULL: per ship, the interpolated time it crossed the
     * lap line, in PAL updates relative to this one (NAN for none). Retail
     * credits a whole update to the lap the crossing update opens, so its
     * lap ends on update boundaries: the floor of the crossing time. A timed
     * ship's completed lap instead ends half an update before the crossing,
     * floor's mean, and the new lap (or, after the last, the race time)
     * takes the difference, in whole centiseconds. */
    const float *crossing;
    int16_t positions_per_lap, last_place;
    uint16_t disabled_count;
    uint8_t ranking_count, laps;
} ShipRaceTiming;

/* Samples the real poll clock inside the existing native critical boundary.
 * Visits all 15 racers in retail order, including per-index versus ship_index
 * differences. Arithmetic wraps at the original word/halfword/byte stores.
 * Lap-time slots 5..8 alias retail's following Ship words (unknown_10c,
 * timer, unknown_114, phase0); lap marks -4..-1 are overwritten f34c bytes
 * and 8..11 unknown_358 bytes. Reached indices outside their owners, other
 * lap slots, or marker_count > INT16_MAX (retail's signed-loop wrap) abort.
 * Ranking-order entries are checked only when placement reads them. Zero/negative
 * marker counts do not access markers. No PAL advancement is invented. */
void ship_race_timing(Ship *, ShipRaceTiming *, int32_t marker_count);
#endif
