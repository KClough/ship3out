/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_COLLISION_VECTORS_H
#define SHIP_MODERN_COLLISION_VECTORS_H
#include <libgte.h>
#include "wipe/gte.h"
#include <stdint.h>
/* 8014b4f8/8014b544/8014b5d8: low-word arithmetic, no GTE effects.
 * Cross scales the wrapped result by an arithmetic >>9; delta is b-a.
 * By-value operands permit output aliasing; all vector pads survive. */
int32_t ship_vector_dot(VECTOR a, VECTOR b);
void ship_vector_cross(VECTOR *out, VECTOR a, VECTOR b);
void ship_vector_delta(VECTOR a, VECTOR b, VECTOR *out);
/* 8014b614: wrapped sum of squares and exact SquareRoot0/full-GTE effects. */
int32_t ship_vector_magnitude(VECTOR, Gte *);
/* 8014b670: requires cosine in [-4095,4095], the actual backed table range.
 * The unclamped caller 800f2278 aborts before passing anything else. */
int32_t ship_inverse_angle(int32_t cosine);
/* 8014b6c0: low twelve bits, folding 2049..4095 only; +2048 survives. */
int32_t ship_angle_fold(int32_t angle);
/* 8014b6e0: copy xyz only, retaining out->pad; by-value aliases are valid. */
void ship_vector_copy(VECTOR *, VECTOR);
#endif
