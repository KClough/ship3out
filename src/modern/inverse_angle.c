/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "collision_vectors.h"
extern const int16_t inverse_cosine_angles[4096];
int32_t ship_inverse_angle(int32_t cosine)
{
    int32_t entry = inverse_cosine_angles[cosine < 0 ? -cosine : cosine];
    return cosine < 0 ? 16384 - entry : entry;
}
