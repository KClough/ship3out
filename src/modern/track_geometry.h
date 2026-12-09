/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_TRACK_GEOMETRY_H
#define SHIP_MODERN_TRACK_GEOMETRY_H
#include <libgte.h>
#include "track.h"
#include "wipe/gte.h"
#include <stdint.h>
/* 8014ad98: four actual vectors, wrapped dot/length products, arithmetic
 * denominator shift, original zero-denominator behavior and cosine clamp.
 * Uses the committed quantized 4096-entry table, not host floating point;
 * SquareRoot0's full GTE effects survive. The retail division-overflow trap
 * aborts instead of invoking native C UB. VECTOR pads are not consulted. */
int32_t ship_quad_angle(VECTOR a, VECTOR b, VECTOR c, VECTOR d, Gte *);
/* 8014b124: a,b,c lengths once, then a-b/b-c/c-a angles. The shared scalar
 * quantization does not replace the three original full-GTE root effects. */
int32_t ship_triangle_angle(VECTOR a, VECTOR b, VECTOR c, Gte *);
/* 801540d4: decoded native point/face owners, two actual plane-distance/GTE
 * calls in original order, wrapped endpoint projection and three output words.
 * Direction/position are values, so out may alias either input owner. */
void ship_weapon_plane_projection(int32_t out[3], VECTOR direction,
    const Circuit *, const TrackFace *, VECTOR position, Gte *);
/* 800eaa04: decoded native circuit and faces. All reached point indices and
 * face+1 (for mode != 1) have backing. Wrapped height projection; only the
 * last two corners switch faces. Returns the retail angle-sum threshold. */
int32_t ship_face_contains(const Circuit *, const TrackFace *, VECTOR,
                           int32_t height, int32_t mode, Gte *);
#endif
