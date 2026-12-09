/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_SHIP_CONSTRUCTION_H
#define SHIP_MODERN_SHIP_CONSTRUCTION_H
#include "ship.h"
#include "racer.h"
#include "ship_scan.h"
#include "lap_slot.h"
#include <stdint.h>

/* The eight retail 4x8 tables at 80175ff8..801761f8, in address order.
 * Host-endian values; the caller supplies the actual shared tuning owner. */
typedef struct {
    uint16_t mass[4][8], max_thrust[4][8], drag_divisor[4][8];
    uint16_t steering_gain[4][8], yaw_rate_limit[4][8], ground_response_divisor[4][8];
    uint16_t speed_cap[4][8], speed_add[4][8];
} ShipRaceTuning;

typedef struct {
    Ship *ships;                     /* complete fifteen-ship backing */
    const Racer *racers;              /* corresponding fifteen type owners */
    const Circuit *circuit;
    const LapSlot *laps;              /* every reached section route */
    const uint8_t *entrants;          /* count entries, indices 0..14 */
    int16_t *order;                   /* sixteen retained signed slots */
    ShipListEntry *active;            /* fifteen entries; unused tail survives */
    int16_t active_count;
    Section *start;                   /* actual start section, not a copy */
    const ShipRaceTuning *tuning;
    int32_t primary, race_mode;
    uint8_t track, count, participant_mode, resource_flags;
    uint8_t force_class_one, boosted_handling;
    int8_t speed_mode;
} ShipRaceConstruction;

/* 80132aec: selective reset and actual circuit-face placement. Alternate is
 * narrowed to a halfword, then tested for nonzero. Retains vector pads and
 * completed_lap_time when resource_flags != 0; all other untouched fields survive.
 * Index, reached face/point/route and section links must name real backing. */
void ship_grid_place(ShipRaceConstruction *, int32_t index, Section *,
                     int16_t alternate, int32_t slot);
/* 801337fc: signed-halfword level/index, original speed/track boost formula;
 * type-zero racers or race_mode exactly one receive zero. */
void ship_grid_boost(ShipRaceConstruction *, int16_t level, int16_t index);
/* 80132f38: original entrant order, alternating predecessor grid, mode-one
 * shared first two slots, ordered placement/tuning/boost and ascending active
 * list rebuild. Count <=16, reached classes <8 and speed rows 0..3. Duplicate
 * entrants retain all repeated writes; no heap allocation or scheduler. */
void ship_race_construct(ShipRaceConstruction *);
/* 80133600: reconstruct the full predecessor grid, use the first matching
 * signed order slot and run selective placement, then set timer to zero.
 * No tuning/boost/list reset. Count <=16 and slot must be initialized: mode
 * one/count one also initializes slot one, even for an unmatched ship. Other
 * missing owners and empty grids abort rather than use unwritten stack data. */
void ship_grid_restart(ShipRaceConstruction *, int32_t index);
#endif
