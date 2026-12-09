/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"

void ship_face_edge_forward(int32_t out[3], const Circuit *circuit, const TrackFace *face)
{
    const TrackPoint *a = &circuit->points[face->point[0]];
    const TrackPoint *b = &circuit->points[face->point[3]];
    const int32_t x = (int32_t)((uint32_t)a->vx - (uint32_t)b->vx) >> 1;
    const int32_t y = (int32_t)((uint32_t)a->vy - (uint32_t)b->vy) >> 1;
    const int32_t z = (int32_t)((uint32_t)a->vz - (uint32_t)b->vz) >> 1;
    out[0] = x; out[1] = y; out[2] = z;
}
