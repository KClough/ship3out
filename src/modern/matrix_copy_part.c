/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "transform_ops.h"

void ship_matrix_copy_part(const MATRIX *source, MATRIX *destination, uint8_t rotation)
{
    for (unsigned column = 0; column < 3; ++column) {
        if (rotation) {
            for (unsigned row = 0; row < 3; ++row)
                destination->m[row][column] = source->m[row][column];
        } else {
            destination->t[column] = source->t[column];
        }
    }
}
