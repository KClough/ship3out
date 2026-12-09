/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"

void ship_boost_speed(Ship *ships, int32_t index)
{
    Ship *ship = &ships[index];
    int32_t boost = 9 * (int32_t)ship->update_displacement;
    const int32_t cap = (5 * (int32_t)ship->speed_cap) >> 2;
    if (cap < boost)
        boost = cap;
    ship->speed = (uint16_t)boost;
    ship->boost = 0;
    ship->yaw_bias = 0;
}
