/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_ops.h"

void ship_circuit_mirror_points(Circuit *circuit)
{
    for (int32_t i = 0; i < circuit->point_count; ++i)
        circuit->points[i].vx = (int32_t)(0u - (uint32_t)circuit->points[i].vx);
}
