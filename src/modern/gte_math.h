#ifndef SHIP_MODERN_GTE_MATH_H
#define SHIP_MODERN_GTE_MATH_H

#include "wipe/gte.h"

/* Retail LIBGTE MSC01 SquareRoot0, including signed-input bit patterns.
 * Writes only GTE LZCS/LZCR. This is the table approximation, not floor(sqrt).
 * The coefficient and neighboring sine tables are ordinary linked data. */
uint32_t ship_square_root0(Gte *gte, int32_t value);

#endif
