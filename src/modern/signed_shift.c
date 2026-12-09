/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
int32_t ship_signed_shift(int32_t value, int32_t shift)
{
    unsigned amount = (uint32_t)shift & 31u;
    if (value > 0)
        return value >> amount;
    int32_t negated = (int32_t)(0u - (uint32_t)value);
    return (int32_t)(0u - (uint32_t)(negated >> amount));
}
