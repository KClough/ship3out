/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
#include "ship_abort.h"
void ship_bird_choose_target(ShipBirds *birds, int32_t index)
{
    const int32_t roll = ship_effect_random(birds->random);
    BirdEntry *bird = &birds->entries[index];
    const Circuit *circuit = birds->circuit;
    if (bird->placement_mode != 2) {
        const TrackPoint *point = &circuit->points[bird->face->point[0]];
        bird->target_x = point->vx;
        bird->target_y = point->vy;
        bird->target_z = point->vz;
        return;
    }
    int32_t face = bird->section->face;
    for (;; ++face) {
        if (face < 0 || face >= circuit->face_count)
            abort();
        if (circuit->faces[face].flags & 1)
            break;
    }
    face += roll & 1 ? -1 : 2;
    if (face < 0 || face >= circuit->face_count)
        abort();
    const TrackFace *edge = &circuit->faces[face];
    const TrackPoint *from = &circuit->points[edge->point[roll & 1 ? 2 : 1]];
    const TrackPoint *to = &circuit->points[edge->point[roll & 1 ? 3 : 0]];
    const uint32_t scale = (uint32_t)ship_effect_random(birds->random) & 0xff;
    bird->target_x = from->vx + ((int32_t)(((uint32_t)to->vx - (uint32_t)from->vx) * scale) >> 8);
    bird->target_y = from->vy + ((int32_t)(((uint32_t)to->vy - (uint32_t)from->vy) * scale) >> 8);
    bird->target_z = from->vz + ((int32_t)(((uint32_t)to->vz - (uint32_t)from->vz) * scale) >> 8);
    bird->landing_offset_x = bird->landing_offset_y = bird->landing_offset_z = 0;
}
