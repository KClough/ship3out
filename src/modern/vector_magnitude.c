/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "collision_vectors.h"
#include "gte_math.h"
int32_t ship_vector_magnitude(VECTOR value, Gte *gte)
{
    return ship_square_root0(gte, ship_vector_dot(value, value));
}
