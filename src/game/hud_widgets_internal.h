#ifndef SHIP_GAME_HUD_WIDGETS_INTERNAL_H
#define SHIP_GAME_HUD_WIDGETS_INTERNAL_H
#include <libgte.h>
#include "hud_widgets.h"
#include "effects.h"

ShipHudMessages ship_hud_standing_advance(int32_t link, const ShipHudStanding *, Racer *);
ShipHudPosition ship_hud_position(const ShipHudWidgets *, const ShipHudStanding *,
                                  const Ship *, const Racer *, const Racer *);
void ship_hud_standing_emit(ShipHudWidgets *, const ShipHudPosition *, const uint8_t *const *,
                            ShipHudMessages);
void ship_hud_pickup_emit(ShipHudWidgets *, int32_t pickup, int32_t blink, uint32_t flags, uint32_t flags_ec);
void ship_hud_race_timer_emit(ShipHudWidgets *, int32_t time, int32_t phase);
void ship_hud_pulse_emit(ShipHudWidgets *, int32_t displacement, int32_t thrust_scalar,
                         int32_t maximum, int32_t control);
int32_t ship_hud_icon_emit(ShipHudWidgets *, int32_t autopilot, uint32_t flags, uint32_t flags_ec,
                           int32_t timer5, int32_t timer11);
int16_t ship_hud_lap_times_advance(int32_t mode, const ShipHudLaps *, Racer *);
void ship_hud_lap_times_emit(ShipHudWidgets *, const ShipHudLaps *, const int32_t times[5],
                             int32_t lap, int16_t banner);
ShipHudArrowPlan ship_hud_rival_arrow_advance(const ShipHudRival *, Ship *, int32_t self, Racer *);
void ship_hud_rival_arrow_emit(ShipHudWidgets *, ShipHudArrowPlan);
void ship_hud_energy_advance(const Ship *, const Racer *, int32_t energy, HudBlink *);
void ship_hud_energy_emit(ShipHudWidgets *, int32_t energy, int32_t fraction, const HudBlink *);
ShipHudRoutePlan ship_hud_route_icon_advance(int32_t mode, const ShipHudRoute *, const Ship *,
                                             Racer *, HudBlink *);
void ship_hud_route_icon_emit(ShipHudWidgets *, ShipHudRoutePlan);

static inline void ship_hud_dot(ShipHudWidgets *ctx, unsigned row, CVECTOR color)
{
    int16_t x = ctx->layout->dot_x[row][ctx->mode], y = ctx->layout->dot_y[row][ctx->mode];
    const int16_t xy[4][2] = {{x, y}, {x + 2, y}, {x, y + 1}, {x + 2, y + 1}};
    ship_renderer_link(ctx->renderer->ot, ship_effect_flat_quad(ctx->renderer, xy, color, true));
}
#endif