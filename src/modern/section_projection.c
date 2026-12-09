/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_physics.h"
#include "collision_vectors.h"
#include <libgte.h>
#include <stdio.h>
#include "ship_abort.h"

static VECTOR difference(VECTOR a, const int32_t b[3])
{
    return (VECTOR){(int32_t)((uint32_t)a.vx - (uint32_t)b[0]), (int32_t)((uint32_t)a.vy - (uint32_t)b[1]),
                    (int32_t)((uint32_t)a.vz - (uint32_t)b[2]), 0};
}

void ship_section_projection(VECTOR *out, VECTOR pos, const int32_t next[3], const int32_t at[3], Gte *gte)
{
     /* zero lengths abort */
    const VECTOR span = {(int32_t)((uint32_t)at[0] - (uint32_t)next[0]), (int32_t)((uint32_t)at[1] - (uint32_t)next[1]),
                         (int32_t)((uint32_t)at[2] - (uint32_t)next[2]), 0};
    const uint32_t first = (uint32_t)ship_vector_magnitude(difference(pos, next), gte);
    const uint32_t second = (uint32_t)ship_vector_magnitude(span, gte);
    const uint32_t third = (uint32_t)ship_vector_magnitude(difference(pos, at), gte);
    if (!first || !second) {
        fprintf(stderr, "ship_section_projection: %s has zero length; retail leaves the projection unwritten "
                        "and its caller reads stale stack words\n",
                !first ? "the ship's offset from the next section's centre" : "the section's span to the next");
        abort();
    }
    const int32_t numerator = (int32_t)((0u - second * second - (first * first + third * third)) << 12);
    const int32_t cosine = numerator / (int32_t)((first * second) << 1);
    if (cosine < -4095 || cosine > 4095) {
        fprintf(stderr, "ship_section_projection: inverse cosine index %d is past the 4096-entry table; retail "
                        "reads live game memory there (an off-track ship within about 100 units of the next "
                        "section's centre)\n", (int)cosine);
        abort();
    }
    const int32_t scale = (int32_t)((uint32_t)rcos(ship_inverse_angle(cosine) >> 2) * first) >> 12;
    const int32_t span_words[3] = {span.vx, span.vy, span.vz};
    int32_t *const out_words[3] = {&out->vx, &out->vy, &out->vz};
    for (unsigned axis = 0; axis < 3; ++axis)
        *out_words[axis] = (int32_t)((uint32_t)next[axis] -
                                     (uint32_t)((int32_t)((uint32_t)span_words[axis] * (uint32_t)scale) /
                                                (int32_t)second));
}
