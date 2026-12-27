/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_FLEET_H
#define SHIP_GAME_RACE_FLEET_H
#include "game_main.h"

/* Borrow the grid, resident poses and ship state until the next view. The
 * single-player cockpit can replace a floor tint partway through the grid. */
typedef struct {
    struct {
        uint8_t pose, selected;
        int16_t phase;
    } grid[16];
    const TrackFace *cockpit_face;
    uint8_t prior_tint[4], cockpit_slot;
    bool phase_step;
} ShipFleetVisit;

ShipEnginePair ship_game_race_update_ships(ShipGame *, int32_t view, ShipFleetVisit *);
void ship_game_race_draw_ships(ShipGame *, int32_t view, const ShipFleetVisit *);
void ship_game_race_view_shadows(const ShipGame *, const ShipFleetVisit *);
#endif
