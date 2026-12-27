#ifndef SHIP_GAME_RACER_PROJECTION_H
#define SHIP_GAME_RACER_PROJECTION_H
#include "game_renderer.h"
#include "hud_packets.h"
#include "racer_runtime.h"

void ship_racer_projection(ShipGameRenderer *game, const ShipRacerClass *parameters);
/* Page assignments survive projection resets and race restarts. */
void ship_racers_bind_views(const ShipRacerRuntime *runtime, ShipViewport views[3][2], ShipDisplay *display);
void ship_racers_visual_reset(const ShipRacerRuntime *runtime, ShipDisplay *display,
                              ShipGameRenderer *game, ShipHudPackets *hud);
#endif
