/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
#include "scene_overlay.h"

void ship_effect_lightning(uint32_t *random_state, CVECTOR color, CVECTOR corners[4])
{
    CVECTOR quarter = {color.r >> 2, color.g >> 2, color.b >> 2, 0};
    if ((ship_effect_random(random_state) & 3) == 1) {
        corners[0] = quarter;
        corners[1] = color;
    } else if ((ship_effect_random(random_state) & 3) == 1) {
        corners[0] = color;
        corners[1] = quarter;
    } else {
        corners[0] = color;
        corners[1] = color;
    }
    if ((ship_effect_random(random_state) & 3) == 1) {
        corners[2] = quarter;
        corners[3] = color;
    } else {
        corners[2] = (ship_effect_random(random_state) & 3) == 1 ? color : quarter;
        corners[3] = quarter;
    }
}

void ship_effect_screen_shade(ShipRenderer *renderer, const DRAWENV *viewport, const CVECTOR corners[4])
{
    POLY_G4 *packet = (void *)renderer->packets;
    renderer->packets += sizeof *packet;
    setPolyG4(packet);
    packet->x0 = packet->x2 = 0;
    packet->x1 = packet->x3 = (uint16_t)viewport->clip.w;
    packet->y0 = packet->y1 = 0;
    packet->y2 = packet->y3 = viewport->clip.h - 1;
    packet->r0 = corners[0].r;
    packet->g0 = corners[0].g;
    packet->b0 = corners[0].b;
    packet->r1 = corners[1].r;
    packet->g1 = corners[1].g;
    packet->b1 = corners[1].b;
    packet->r2 = corners[2].r;
    packet->g2 = corners[2].g;
    packet->b2 = corners[2].b;
    packet->r3 = corners[3].r;
    packet->g3 = corners[3].g;
    packet->b3 = corners[3].b;
    addPrim(&renderer->ot[1072], packet);
    if (ship_scene_on) {
        SceneOverlay draw = { .corners = 4, .bucket = SCENE_OVERLAY_BACK,
            .xy = {{0, 0}, {viewport->clip.w, 0}, {0, viewport->clip.h - 1},
                   {viewport->clip.w, viewport->clip.h - 1}} };
        for (unsigned k = 0; k < 4; k++) {
            draw.color[k][0] = corners[k].r;
            draw.color[k][1] = corners[k].g;
            draw.color[k][2] = corners[k].b;
        }
        ship_scene_overlay(&draw, NULL);
    }
}
