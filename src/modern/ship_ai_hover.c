/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"
#include <libgte.h>
#include <stdbool.h>

void ship_ai_hover(Ship *ships, int32_t index, int32_t *wander, int32_t speed_scale,
                   void (*next)())
{
    Ship *ship = &ships[index];
    ship->last_section = ship->section;
    const bool reset = ship->timer == 0x14c;
    if (reset) {
        ship->phase0 = ship->pos.vy;
        wander[index] = 0;
    }
    const uint32_t angle = (uint32_t)(ship->timer >> 1) * (3u * (uint32_t)index + 0x50u);
    ship->pos.vy = (int32_t)((uint32_t)ship->phase0 + (uint32_t)(rsin((int32_t)angle) >> 7));
    ship->timer = (int32_t)((uint32_t)ship->timer - (uint32_t)speed_scale);
    if (ship->timer <= 0)
        ship->handler = next;
}
