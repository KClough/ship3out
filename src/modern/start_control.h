/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_START_CONTROL_H
#define SHIP_MODERN_START_CONTROL_H
#include "camera_simulation.h"

/* 801196cc. view uses these same racers/ships. countdown is 80175cd4,
 * launch is 80173ae8 and started is 801d1b3d. Expiry installs the actual
 * native player/AI entry points.
 *
 * PAL 2X-8X: step is the update's share (count 0 for stock PAL). Phase 0
 * runs the countdown, the release and the view toggle once per update;
 * every phase takes its share of the hover bob (between the update's two
 * PAL heights), nose dip, thrust ramp and airbrakes. The rumble on a
 * launch-band thrust tests the update's last phase. */
typedef struct {
    ShipViewToggle view;
    int32_t *wander, *countdown, *launch;
    const uint16_t *airbrakes;
    int8_t *started;
    int32_t viewed, speed_scale, physics_shift;
    ShipMotionStep step;
} ShipStartControl;

void ship_start_control(Ship *, int32_t index, const volatile ControlState *,
                        const ShipStartControl *);
#endif
