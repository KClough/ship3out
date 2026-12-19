/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "scene_submit.h"

/* Rows/translation scaled by aspect/256 with retail's wrapped 32-bit
 * products; row 1 coefficients truncate to their 16-bit storage. */
static int32_t scale(int32_t value, int32_t factor)
{
    return (int32_t)((uint32_t)value * (uint32_t)factor) >> 8;
}

void ship_scene_scale_matrix(MATRIX *object, s32 aspect, s32 depth)
{
    object->t[1] = scale(object->t[1], aspect);
    object->m[1][0] = (short)scale(object->m[1][0], aspect);
    object->m[1][1] = (short)scale(object->m[1][1], aspect);
    object->m[1][2] = (short)scale(object->m[1][2], aspect);
    object->t[2] = (int32_t)((uint32_t)object->t[2] + (uint32_t)depth);
}

void ship_scene_scale_transform(Gte *gte, TransformObject *arg0, s32 aspect, s32 depth)
{
    ship_scene_scale_matrix(ship_scene_resolve_transform(gte, arg0), aspect, depth);
}
