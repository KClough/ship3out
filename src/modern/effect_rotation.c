/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_rotation(MATRIX *matrix, ViewObject *object, int16_t x, int16_t y, int16_t z)
{
    int32_t sx = rsin(x), sy = rsin(y), sz = rsin(z), cx = rcos(x), cy = rcos(y), cz = rcos(z);
    int32_t sxsz = (sx * sz) >> 12, sxsy = (sx * sy) >> 12;
    matrix->m[0][0] = ((cx * cz) >> 12) + ((sxsz * sy) >> 12);
    matrix->m[0][1] = ((cx * sz) >> 12) - ((sxsy * cz) >> 12);
    matrix->m[0][2] = (-sx * cy) >> 12;
    matrix->m[1][0] = -(sz * cy) >> 12;
    matrix->m[1][1] = (cy * cz) >> 12;
    matrix->m[1][2] = -sy;
    matrix->m[2][0] = ((sx * cz) >> 12) - ((((cx * sy) >> 12) * sz) >> 12);
    matrix->m[2][1] = sxsz + ((((cx * sy) >> 12) * cz) >> 12);
    matrix->m[2][2] = (cy * cx) >> 12;
    object->transform_dirty = 1;
}
