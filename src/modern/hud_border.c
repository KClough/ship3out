/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_widgets.h"
#include "effects.h"
#include "scene_overlay.h"
void ship_hud_border(ShipRenderer *renderer, int32_t mode)
{
    if (mode)
        return;
    const int16_t vertices[9][4][2] = {{{198, 80}, {217, 80}, {198, 92}, {217, 86}},
                                       {{293, 80}, {312, 80}, {293, 86}, {312, 92}},
                                       {{198, 130}, {217, 136}, {198, 142}, {217, 142}},
                                       {{293, 136}, {312, 130}, {293, 142}, {312, 142}},
                                       {{198, 92}, {217, 86}, {237, 111}, {255, 105}},
                                       {{293, 86}, {312, 92}, {255, 105}, {273, 111}},
                                       {{273, 111}, {312, 130}, {255, 117}, {293, 136}},
                                       {{237, 111}, {255, 117}, {198, 130}, {217, 136}},
                                       {{255, 105}, {273, 111}, {237, 111}, {255, 117}}};
    for (unsigned i = 0; i < 9; ++i) {
        int16_t xy[4][2];
        for (unsigned j = 0; j < 4; ++j) {
            xy[j][0] = vertices[i][j][0] - 173;
            xy[j][1] = vertices[i][j][1] - 47;
        }
        ship_renderer_link(renderer->ot,
                           ship_effect_flat_quad(renderer, xy, (CVECTOR){255, 0, 0, 0}, false));
        ship_overlay_flat(xy, (CVECTOR){255, 0, 0, 0}, 0, false);
    }
}
