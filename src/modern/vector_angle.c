/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "angle_internal.h"
#include "collision_vectors.h"
int32_t ship_vector_angle(VECTOR a, VECTOR b, Gte *gte)
{
    int32_t dot = ship_vector_dot(a, b);
    int32_t first = ship_vector_magnitude(a, gte);
    int32_t second = ship_vector_magnitude(b, gte);
    int32_t denominator = (int32_t)((uint32_t)first * (uint32_t)second) >> 12;
    return ship_angle_quantized(dot,denominator);
}
