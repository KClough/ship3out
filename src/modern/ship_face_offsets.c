/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include <string.h>

void ship_face_offsets(const Circuit *circuit, Ship *ships, int16_t index,
                       int16_t *lateral, int16_t *longitudinal)
{
    Ship *ship = &ships[index];
    const Section *section = ship->section;
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1))
        ++face;
    const TrackPoint *a = &circuit->points[face->point[0]];
    const TrackPoint *b = &circuit->points[face->point[3]];
    const uint32_t edge[3] = {(uint32_t)a->vx - (uint32_t)b->vx,
        (uint32_t)a->vy - (uint32_t)b->vy, (uint32_t)a->vz - (uint32_t)b->vz};
    const uint32_t delta[3] = {(uint32_t)section->pos[0] - (uint32_t)ship->pos.vx,
        (uint32_t)section->pos[1] - (uint32_t)ship->pos.vy,
        (uint32_t)section->pos[2] - (uint32_t)ship->pos.vz};
    const uint32_t projection[3] = {(uint32_t)section->pos[0] - (uint32_t)b->vx,
        (uint32_t)section->pos[1] - (uint32_t)b->vy, (uint32_t)section->pos[2] - (uint32_t)b->vz};
    uint32_t across = 0, along = 0;
    for (unsigned i = 0; i < 3; ++i) {
        across += delta[i] * edge[i];
        along += projection[i] * edge[i];
    }
    const int16_t value = (int16_t)((int32_t)(0u - across) >> 16);
    *lateral = value;
    *longitudinal = (int16_t)((int32_t)along >> 16);
    memcpy(ship->track_lateral_offset_bytes, &value, sizeof value);
}
