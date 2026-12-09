/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "collision_vectors.h"
int32_t ship_vector_dot(VECTOR a, VECTOR b)
{
    return (int32_t)((uint32_t)a.vx * (uint32_t)b.vx +
        (uint32_t)a.vy * (uint32_t)b.vy + (uint32_t)a.vz * (uint32_t)b.vz);
}
