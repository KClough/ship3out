/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_RACE_VIEW_H
#define SHIP_RACE_VIEW_H
#include "game_main.h"

/* The HUD advances before a missing controller can halt the race. Keep
 * that decision and its timing, not glyphs or a renderer packet cursor. */
typedef struct {
    ShipHudWidgets widgets;
    ShipHudFrame frame;
    ShipHudPlan plan;
    bool visible;
} ShipHudVisit;

typedef struct {
    Gte insertion; /* DPCS results before bird, spawn and event arithmetic */
    unsigned inserted;
    bool updated;
    int32_t fade;
    uint32_t seed;
} ShipTrailVisit;

void ship_game_race_view_menu(ShipGame *);
void ship_game_race_select_view(ShipGame *, int32_t index);
void ship_game_race_project_view(ShipGame *, int32_t index);
void ship_game_race_update_hud(ShipGame *, int32_t index, ShipHudVisit *);
void ship_game_race_draw_hud(ShipGame *, int32_t index, const ShipHudVisit *);
int ship_game_race_update_controller(ShipGame *, int32_t index);
void ship_game_race_draw_controller(ShipGame *, int32_t index, int status);
void ship_game_race_update_rings(ShipGame *, int32_t view, ShipTrailVisit *);
void ship_game_race_draw_rings(ShipGame *, int32_t view, bool first, const ShipTrailVisit *);
void ship_game_race_update_trails(ShipGame *, ShipTrailVisit *);
void ship_game_race_draw_trails(ShipGame *, const ShipTrailVisit *);
#endif
