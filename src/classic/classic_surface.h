#ifndef SHIP_CLASSIC_SURFACE_H
#define SHIP_CLASSIC_SURFACE_H

#include "effects.h"

/* Both wet-road reflections and plasma decals come from the same native
 * glow builder. Sort the entire diamond by its projected centre. */
static inline void classic_surface_fan(ShipRenderer *r, const uint32_t center[3],
                                       const uint32_t xy[4], const uint8_t rgb[3])
{
    ship_gte_vector(r->gte, 0, center[0], center[1], center[2]);
    gte_execute(r->gte, SHIP_GTE_RTPS);
    const uint32_t origin = gte_read_data(r->gte, 14);
    const int depth = (int)gte_read_data(r->gte, 19) - 128;
    ShipOrderingTag *bucket = r->ot + (depth > 0 ? depth >> 6 : 0);
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned next = (i + 1) & 3;
        POLY_G3 *p = (void *)r->packets;
        r->packets += sizeof *p;
        setPolyG3(p);
        setSemiTrans(p, 1);
        setRGB0(p, rgb[0], rgb[1], rgb[2]);
        setRGB1(p, 0, 0, 0);
        setRGB2(p, 0, 0, 0);
        setXY3(p, origin, origin >> 16, xy[i], xy[i] >> 16, xy[next], xy[next] >> 16);
        ship_renderer_link(bucket, p);
    }
}

#endif
