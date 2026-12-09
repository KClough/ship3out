/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_simulation.h"

int32_t ship_random_offset_peek(int32_t part_a, int32_t part_b)
{
    return ship_random_peek((int32_t)((uint32_t)part_a + 2560u), part_b);
}
