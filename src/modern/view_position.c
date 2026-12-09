/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "transform_ops.h"

void ship_view_position(ViewObject *object, int32_t x, int32_t y, int32_t z)
{
    object->x = x;
    object->y = y;
    object->z = z;
    object->transform_dirty = 1;
}
