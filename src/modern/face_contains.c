/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "track_geometry.h"

int32_t ship_face_contains(const Circuit *circuit, const TrackFace *face,
                           VECTOR position, int32_t height, int32_t mode, Gte *gte)
{
    int32_t flat[3];
    const int32_t coordinates[3] = {position.vx, position.vy, position.vz};
    const int16_t normal[3] = {face->normal.vx, face->normal.vy, face->normal.vz};
    for (unsigned axis = 0; axis < 3; ++axis) {
        int32_t product = (int32_t)((uint32_t)(int32_t)normal[axis] * (uint32_t)height);
        flat[axis] = (int32_t)((uint32_t)coordinates[axis] - (uint32_t)(product >> 12));
    }
    /* First two vertices always come from the original face. Only the last
     * two use face+1 for every mode other than exactly one. */
    int16_t indices[4] = {face->point[3], face->point[2], 0, 0};
    if (mode != 1) ++face;
    indices[2] = face->point[0]; indices[3] = face->point[1];
    VECTOR points[4];
    for (unsigned i = 0; i < 4; ++i) {
        const TrackPoint *point = &circuit->points[indices[i]];
        points[i] = (VECTOR){
            (int32_t)((uint32_t)flat[0] - (uint32_t)point->vx),
            (int32_t)((uint32_t)flat[1] - (uint32_t)point->vy),
            (int32_t)((uint32_t)flat[2] - (uint32_t)point->vz), 0};
    }
    return ship_quad_angle(points[0], points[1], points[2], points[3], gte) >= 30001;
}
