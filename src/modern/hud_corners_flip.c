/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_corners.h"
void ship_hud_corners_flip(ShipHudCorners corners)
{
    int16_t first = corners[0][1], second = corners[1][1];
    corners[0][1] = corners[2][1];
    corners[1][1] = corners[3][1];
    corners[2][1] = first;
    corners[3][1] = second;
}
