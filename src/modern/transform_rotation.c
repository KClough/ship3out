/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "transform_ops.h"
#include <libgte.h>

void ship_transform_rotation(TransformObject *transform, int16_t rz, int16_t ry, int16_t rx)
{
    const int32_t sx = (int16_t)rsin(rx), sy = (int16_t)rsin(ry), sz = (int16_t)rsin(rz);
    const int32_t cx = (int16_t)rcos(rx), cy = (int16_t)rcos(ry), cz = (int16_t)rcos(rz);
    const int32_t p1 = (sz * sy) >> 12, f = sy * cz;
    transform->local_m21 = (int16_t)sy;
    transform->transform_dirty = 1;
    transform->local_m00 = (int16_t)(((cx * cz) >> 12) - ((p1 * sx) >> 12));
    transform->local_m01 = (int16_t)((sz * cy) >> 12);
    transform->local_m02 = (int16_t)((-(sx * cz) >> 12) - ((p1 * cx) >> 12));
    transform->local_m10 = (int16_t)((-(sz * cx) >> 12) - (((f >> 12) * sx) >> 12));
    transform->local_m11 = (int16_t)((cy * cz) >> 12);
    transform->local_m20 = (int16_t)((cy * sx) >> 12);
    transform->local_m22 = (int16_t)((cy * cx) >> 12);
    transform->local_m12 = (int16_t)(((sz * sx) >> 12) - (((f >> 12) * cx) >> 12));
}
