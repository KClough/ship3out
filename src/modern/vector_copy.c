/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "collision_vectors.h"
void ship_vector_copy(VECTOR *out, VECTOR value)
{
    out->vx = value.vx;
    out->vy = value.vy;
    out->vz = value.vz;
}
