/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "track_geometry.h"
#include "effects.h"
void ship_weapon_plane_projection(int32_t out[3], VECTOR direction,
    const Circuit *circuit, const TrackFace *face, VECTOR position, Gte *gte)
{
    const TrackPoint *source = &circuit->points[face->point[0]];
    VECTOR point = {source->vx, source->vy, source->vz, 0};
    direction.vx = (int32_t)((uint32_t)position.vx + (uint32_t)(direction.vx >> 6));
    direction.vy = (int32_t)((uint32_t)position.vy + (uint32_t)(direction.vy >> 6));
    direction.vz = (int32_t)((uint32_t)position.vz + (uint32_t)(direction.vz >> 6));
    int32_t distance = ship_effect_plane_distance(gte, point, direction, face->normal);
    distance = (int32_t)((uint32_t)distance - (uint32_t)ship_effect_plane_distance(gte, point, position, face->normal));
    int32_t x = (int32_t)((uint32_t)direction.vx - (uint32_t)((int32_t)((uint32_t)distance * (uint32_t)face->normal.vx) >> 12));
    int32_t y = (int32_t)((uint32_t)direction.vy - (uint32_t)((int32_t)((uint32_t)distance * (uint32_t)face->normal.vy) >> 12));
    int32_t z_product = (int32_t)((uint32_t)distance * (uint32_t)face->normal.vz);
    out[0] = (int32_t)((uint32_t)x - (uint32_t)position.vx);
    out[1] = (int32_t)((uint32_t)y - (uint32_t)position.vy);
    out[2] = (int32_t)((uint32_t)direction.vz - (uint32_t)(z_product >> 12) - (uint32_t)position.vz);
}
