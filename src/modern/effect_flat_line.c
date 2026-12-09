/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "scene_overlay.h"
void ship_effect_flat_line(ShipRenderer *renderer, const int16_t xy[2][2], int32_t depth,
                           CVECTOR color, uint8_t semi)
{
    LINE_F2 *packet = (void *)renderer->packets;
    renderer->packets += sizeof *packet;
    setLineF2(packet);
    setSemiTrans(packet, semi);
    packet->x0 = xy[0][0];
    packet->y0 = xy[0][1];
    packet->x1 = xy[1][0];
    packet->y1 = xy[1][1];
    packet->r0 = color.r;
    packet->g0 = color.g;
    packet->b0 = color.b;
    /* Frontend rules are axis-aligned. Give them the same inclusive length
     * and one-picture-pixel width as the native line packet. */
    if (ship_scene_on && !depth && (xy[0][0] == xy[1][0] || xy[0][1] == xy[1][1])) {
        const int16_t left = xy[0][0] < xy[1][0] ? xy[0][0] : xy[1][0];
        const int16_t right = (xy[0][0] > xy[1][0] ? xy[0][0] : xy[1][0]) + 1;
        const int16_t top = xy[0][1] < xy[1][1] ? xy[0][1] : xy[1][1];
        const int16_t bottom = (xy[0][1] > xy[1][1] ? xy[0][1] : xy[1][1]) + 1;
        const int16_t quad[4][2] = {{left, top}, {right, top}, {left, bottom}, {right, bottom}};
        ship_overlay_flat(quad, color, 0, semi);
    }
    addPrim(&renderer->ot[depth >> 6], packet);
}
