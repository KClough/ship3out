/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"

int32_t ship_abs(int32_t value)
{
    return value < 0 ? (int32_t)(0u - (uint32_t)value) : value;
}
