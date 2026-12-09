/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "track_geometry.h"
#include "angle_internal.h"
#include "collision_vectors.h"
int32_t ship_triangle_angle(VECTOR a, VECTOR b, VECTOR c, Gte *gte)
{
    const VECTOR *const points[3] = {&a,&b,&c};
    int32_t lengths[3];
    for (unsigned i = 0; i < 3; ++i) {
        lengths[i] = ship_vector_magnitude(*points[i], gte);
    }
    int32_t sum = 0;
    for (unsigned i = 0; i < 3; ++i) {
        unsigned next = (i + 1) % 3;
        const VECTOR *p = points[i], *q = points[next];
        int32_t dot = ship_vector_dot(*p, *q);
        int32_t denominator = (int32_t)((uint32_t)lengths[i]*(uint32_t)lengths[next]) >> 12;
        sum += ship_angle_quantized(dot,denominator);
    }
    return sum;
}
