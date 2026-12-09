/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"
POLY_F3 *ship_effect_flat_triangle(ShipRenderer *renderer, const int16_t xy[3][2], CVECTOR color,
                                   int16_t semi)
{
    POLY_F3 *packet = (void *)renderer->packets;
    renderer->packets += sizeof *packet;
    setPolyF3(packet);
    setSemiTrans(packet, semi);
    packet->x0 = xy[0][0];
    packet->y0 = xy[0][1];
    packet->x1 = xy[1][0];
    packet->y1 = xy[1][1];
    packet->x2 = xy[2][0];
    packet->y2 = xy[2][1];
    packet->r0 = color.r;
    packet->g0 = color.g;
    packet->b0 = color.b;
    return packet;
}
