/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_corners.h"
void ship_hud_corners_mirror(ShipHudCorners corners)
{
    int16_t first = corners[0][0], third = corners[2][0];
    corners[0][0] = corners[1][0];
    corners[1][0] = first;
    corners[2][0] = corners[3][0];
    corners[3][0] = third;
}
