/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "collision_vectors.h"
void ship_vector_cross(VECTOR *out, VECTOR a, VECTOR b)
{
    out->vx = (int32_t)((uint32_t)a.vy * (uint32_t)b.vz - (uint32_t)a.vz * (uint32_t)b.vy) >> 9;
    out->vy = (int32_t)((uint32_t)a.vz * (uint32_t)b.vx - (uint32_t)a.vx * (uint32_t)b.vz) >> 9;
    out->vz = (int32_t)((uint32_t)a.vx * (uint32_t)b.vy - (uint32_t)a.vy * (uint32_t)b.vx) >> 9;
}
