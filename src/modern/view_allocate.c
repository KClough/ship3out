/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "transform_ops.h"
#include "heap.h"

TransformObject *ship_view_allocate(void)
{
    TransformObject *object = ship_heap_alloc_rear(ship_active_heap, sizeof *object);
    if (!object) return NULL;
    object->local_m00 = 0x1000;
    object->local_m11 = 0x1000;
    object->local_m21 = 0x1000;
    object->parent = NULL;
    object->unknown_48 = 0;
    object->unknown_4c = 0;
    object->local_tx = 0;
    object->local_ty = 0;
    object->local_tz = 0;
    object->local_m01 = 0;
    object->local_m02 = 0;
    object->local_m10 = 0;
    object->local_m12 = 0;
    object->local_m20 = 0;
    object->local_m22 = 0;
    object->transform_dirty = 1;
    return object;
}
