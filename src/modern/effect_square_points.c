/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_square_points(const ViewCamera *camera, const RacerResetEntry *record, int32_t scale,
                               int32_t *count, SVECTOR *out0, SVECTOR *out1, SVECTOR *out2, SVECTOR *out3)
{
     /* trail points inline */
    SVECTOR points[4];
    *count = (int32_t)((uint32_t)*count + 1u);
    ship_effect_trail_points(camera, record, scale, scale, points);
    SVECTOR *const out[4] = {out0, out1, out2, out3};
    for (unsigned i = 0; i < 4; ++i) {
        out[i]->vx = points[i].vx;
        out[i]->vy = points[i].vy;
        out[i]->vz = points[i].vz;
    }
}
