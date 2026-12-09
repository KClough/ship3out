/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_corners.h"
#include <string.h>
void ship_hud_corners_rotate_back(ShipHudCorners corners)
{
    ShipHudCorners old;
    memcpy(old, corners, sizeof old);
    static const unsigned from[4] = {1, 3, 0, 2};
    for (unsigned i = 0; i < 4; ++i) {
        corners[i][0] = old[from[i]][0];
        corners[i][1] = old[from[i]][1];
    }
}
