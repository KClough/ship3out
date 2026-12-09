/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_ANGLE_INTERNAL_H
#define SHIP_MODERN_ANGLE_INTERNAL_H
#include "collision_vectors.h"
#include <stdint.h>
#include "ship_abort.h"
/* Scalar tail shared by M's vector/triangle/quad operations. The callers
 * retain their distinct original SquareRoot0 count and execution order. */
static inline int32_t ship_angle_quantized(int32_t dot, int32_t denominator)
{
    int32_t cosine = 4095;
    if (denominator != 0) {
        if (dot == INT32_MIN && denominator == -1)
            abort(); /* Retail signed-division overflow trap. */
        cosine = dot / denominator;
    }
    if (cosine > 4095) cosine = 4095;
    if (cosine < -4095) cosine = -4095;
    return ship_inverse_angle(cosine);
}
#endif
