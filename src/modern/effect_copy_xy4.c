/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_copy_xy4(SVECTOR *d0, SVECTOR *d1, SVECTOR *d2, SVECTOR *d3,
                          const SVECTOR *s0, const SVECTOR *s1, const SVECTOR *s2, const SVECTOR *s3)
{
    d0->vx = s0->vx; d0->vy = s0->vy;
    d1->vx = s1->vx; d1->vy = s1->vy;
    d2->vx = s2->vx; d2->vy = s2->vy;
    d3->vx = s3->vx; d3->vy = s3->vy;
}
