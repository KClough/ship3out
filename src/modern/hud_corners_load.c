/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_corners.h"
void ship_hud_corners_load(const QuadTextureResource *texture, ShipHudCorners corners)
{
    const uint8_t *uv[8] = {texture->u_top_left, texture->v_top_left, texture->u_top_right,
                            texture->v_top_right, texture->u_bottom_left, texture->v_bottom_left,
                            texture->u_bottom_right, texture->v_bottom_right};
    for (unsigned i = 0; i < 8; ++i)
        corners[i / 2][i % 2] = (int16_t)(uv[i][0] | uv[i][1] << 8);
}
