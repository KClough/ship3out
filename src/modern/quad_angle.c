/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "track_geometry.h"
#include "angle_internal.h"
#include "collision_vectors.h"

int32_t ship_quad_angle(VECTOR a, VECTOR b, VECTOR c, VECTOR d, Gte *gte)
{
    const VECTOR *const points[4] = {&a, &b, &c, &d};
    int32_t lengths[4];
    for (unsigned i = 0; i < 4; ++i) {
        lengths[i] = ship_vector_magnitude(*points[i], gte);
    }
    /* Retail's actual edge order is a,c,d,b, not the parameter order. */
    static const unsigned edges[4][2] = {{0,2}, {2,3}, {3,1}, {1,0}};
    int32_t sum = 0;
    for (unsigned i = 0; i < 4; ++i) {
        unsigned first = edges[i][0], second = edges[i][1];
        const VECTOR *p = points[first], *q = points[second];
        int32_t dot = ship_vector_dot(*p, *q);
        int32_t denominator = (int32_t)((uint32_t)lengths[first] * (uint32_t)lengths[second]) >> 12;
        sum += ship_angle_quantized(dot,denominator);
    }
    return sum;
}
