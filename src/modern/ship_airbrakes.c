/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"

static void brake(int16_t *value, int target, int32_t delta)
{
    int next = *value;
    if (target == 256) {
        next = (int16_t)(uint16_t)((uint16_t)*value + (uint32_t)delta);
    } else if (next < target && target) {
        next += delta;
        if (next > target) next = target;
    } else if (next > target) {
        next -= delta;
        if (next < target) next = target;
    }
    *value = (int16_t)(next < 0 ? 0 : next > 256 ? 256 : next);
}

void ship_airbrakes_step(Ship *ship, const volatile uint32_t *buttons, uint16_t airbrakes, ShipMotionStep step)
{
    const int32_t delta = ship_motion_delta(step, 0x26);
    const unsigned left = airbrakes & 255u, right = airbrakes >> 8;
    brake(&ship->left_airbrake, (*buttons & 0x800) ? 256 : (int)(left + (left >= 128)), delta);
    brake(&ship->right_airbrake, (*buttons & 0x400) ? 256 : (int)(right + (right >= 128)), delta);
}

void ship_airbrakes(Ship *ship, const volatile uint32_t *buttons)
{
    ship_airbrakes_step(ship, buttons, 0, (ShipMotionStep){0});
}
