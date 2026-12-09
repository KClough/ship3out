/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

POLY_G4 *ship_effect_gouraud_quad(ShipRenderer *ctx, const int16_t xy[4][2],
                                  const CVECTOR colors[4], bool semi, uint32_t *retail_packet_bytes)
{
    POLY_G4 *p = (void *)ctx->packets;
    ctx->packets += sizeof *p;
    /* This counter is game-visible retail packet accounting, not a host
     * allocation size. Native allocation above uses the actual SDK type. */
    *retail_packet_bytes += 36;
    setPolyG4(p);
    setSemiTrans(p, semi);
    setXY4(p, xy[0][0], xy[0][1], xy[1][0], xy[1][1], xy[2][0], xy[2][1], xy[3][0], xy[3][1]);
    setRGB0(p, colors[0].r, colors[0].g, colors[0].b);
    p->r1 = colors[1].r;
    p->g1 = colors[1].g;
    p->b1 = colors[1].b;
    p->r2 = colors[2].r;
    p->g2 = colors[2].g;
    p->b2 = colors[2].b;
    p->r3 = colors[3].r;
    p->g3 = colors[3].g;
    p->b3 = colors[3].b;
    return p;
}
