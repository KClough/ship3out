/* 80135de8: maintained native version of retail Euler-matrix builder.
 * Only the nine rotation halfwords change; translation and padding survive. */
#include "game_scalars.h"
#include <libgte.h>

void ship_matrix_euler(MATRIX *matrix, int16_t x, int16_t y, int16_t z)
{
    const int32_t sx = rsin(x), sy = rsin(y), sz = rsin(z);
    const int32_t cx = rcos(x), cy = rcos(y), cz = rcos(z);
    const int32_t sxsy = (sx * sy) >> 12;
    const int32_t cxsy = (cx * sy) >> 12;
    matrix->m[0][0] = (cy * cz) >> 12;
    matrix->m[0][1] = (-cy * sz) >> 12;
    matrix->m[1][0] = ((cx * sz) >> 12) - ((sxsy * cz) >> 12);
    matrix->m[1][1] = ((cx * cz) >> 12) + ((sxsy * sz) >> 12);
    matrix->m[0][2] = -sy;
    matrix->m[1][2] = (-sx * cy) >> 12;
    matrix->m[2][0] = ((sx * sz) >> 12) + ((cxsy * cz) >> 12);
    matrix->m[2][2] = (cx * cy) >> 12;
    matrix->m[2][1] = ((sx * cz) >> 12) - ((cxsy * sz) >> 12);
}
