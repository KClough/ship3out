/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
int32_t ship_random_peek(int32_t part_a, int32_t part_b)
{
    int32_t sum = (int32_t)((uint32_t)part_a + (uint32_t)part_b);
    return ((uint32_t)(sum >> 1) ^ ((uint32_t)sum << 3)) & 0x7fffu;
}
