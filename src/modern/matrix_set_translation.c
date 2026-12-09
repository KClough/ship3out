/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

void ship_matrix_set_translation(MATRIX *matrix, int32_t x, int32_t y, int32_t z)
{
    matrix->t[0] = x;
    matrix->t[1] = y;
    matrix->t[2] = z;
}
