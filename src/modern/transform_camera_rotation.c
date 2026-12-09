/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "transform_ops.h"
#include <libgte.h>

void ship_transform_camera_rotation(TransformObject *transform, int16_t a, int16_t b, int16_t c)
{
    const int32_t sa = (int16_t)rsin(a), sb = (int16_t)rsin(b), sc = (int16_t)rsin(c);
    const int32_t ca = (int16_t)rcos(a), cb = (int16_t)rcos(b), cc = (int16_t)rcos(c);
    const int32_t sa_sb = (sa * sb) >> 12, ca_sb = (ca * sb) >> 12;
    transform->transform_dirty = 1;
    transform->local_m00 = (int16_t)((cb * cc) >> 12);
    transform->local_m01 = (int16_t)((-cb * sc) >> 12);
    transform->local_m10 = (int16_t)(((ca * sc) >> 12) - ((sa_sb * cc) >> 12));
    transform->local_m11 = (int16_t)(((ca * cc) >> 12) + ((sa_sb * sc) >> 12));
    transform->local_m02 = (int16_t)-sb;
    transform->local_m12 = (int16_t)((-sa * cb) >> 12);
    transform->local_m20 = (int16_t)(((sa * sc) >> 12) + ((ca_sb * cc) >> 12));
    transform->local_m22 = (int16_t)((ca * cb) >> 12);
    transform->local_m21 = (int16_t)(((sa * cc) >> 12) - ((ca_sb * sc) >> 12));
}
