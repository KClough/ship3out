/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "collision_vectors.h"
void ship_vector_delta(VECTOR a, VECTOR b, VECTOR *out)
{
    out->vx = (int32_t)((uint32_t)b.vx - (uint32_t)a.vx);
    out->vy = (int32_t)((uint32_t)b.vy - (uint32_t)a.vy);
    out->vz = (int32_t)((uint32_t)b.vz - (uint32_t)a.vz);
}
