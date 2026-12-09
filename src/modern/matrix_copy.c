/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "transform_ops.h"

void ship_matrix_copy(const MATRIX *source, MATRIX *destination)
{
    for (unsigned column = 0; column < 3; ++column) {
        for (unsigned row = 0; row < 3; ++row)
            destination->m[row][column] = source->m[row][column];
        destination->t[column] = source->t[column];
    }
}
