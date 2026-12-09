/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_ops.h"

void ship_circuit_mirror_faces(Circuit *circuit)
{
    for (int32_t i = 0; i < circuit->face_count; ++i) {
        TrackFace *face = &circuit->faces[i];
        const int16_t point0 = face->point[0], point1 = face->point[1];
        face->normal.vx = (int16_t)(uint16_t)(0u - (uint16_t)face->normal.vx);
        face->point[0] = face->point[3];
        face->point[3] = point0;
        face->point[1] = face->point[2];
        face->point[2] = point1;
    }
}
