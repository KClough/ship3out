/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_RACE_EFFECT_VISIT_H
#define SHIP_RACE_EFFECT_VISIT_H
#include "game_main.h"

/* The driving projection can retire birds, move spawns and consume sparks.
 * Keep those observations, not packets. Script objects and visibility stamps
 * remain valid until the next local visit. No initialization is required. */
typedef struct {
    ShipBirdSamples birds;
    ShipSpawnView spawns;
#ifdef SHIP_PSX
    /* Borrow the idle substep workspace through both pictures. */
    ShipPoolSample *pool;
#else
    ShipPoolSample pool, full;
#endif
    CVECTOR lightning[4];
    int16_t scripts;
    uint8_t weather_offset;
    bool running;
} ShipEffectVisit;

void ship_game_race_update_birds(ShipGame *, ShipEffectVisit *);
void ship_game_race_draw_birds(ShipGame *, const ShipEffectVisit *);
void ship_game_race_update_droid(ShipGame *);
void ship_game_race_draw_droid(ShipGame *);
void ship_game_race_update_effects(ShipGame *, ShipEffectVisit *);
void ship_game_race_draw_effects(ShipGame *, const ShipEffectVisit *);
void ship_game_race_update_tail(ShipGame *, int32_t index, ShipEffectVisit *);
void ship_game_race_draw_tail(ShipGame *, int32_t index, const ShipEffectVisit *);
void ship_game_race_update_flush(ShipGame *, ShipEffectVisit *);
void ship_game_race_draw_flush(ShipGame *, const ShipEffectVisit *);
#endif
