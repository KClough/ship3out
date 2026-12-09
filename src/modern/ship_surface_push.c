/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
void ship_surface_push(Ship *ship, const TrackFace *face, int32_t contact,
                       int32_t speed, int32_t physics_shift)
{
    if (contact >= 31)
        return;
    VECTOR *target = contact <= 0 ? &ship->pos : &ship->vel;
    uint32_t scale = (uint32_t)speed * 77u;
    unsigned xz_shift = ((uint32_t)physics_shift + 6u) & 31u;
    unsigned y_shift = ((uint32_t)physics_shift + 7u) & 31u;
    target->vx = (int32_t)((uint32_t)target->vx + (uint32_t)((int32_t)((uint32_t)(face->normal.vx >> 3) * scale) >> xz_shift));
    target->vy = (int32_t)((uint32_t)target->vy + (uint32_t)((int32_t)((uint32_t)(face->normal.vy >> 3) * scale) >> y_shift));
    target->vz = (int32_t)((uint32_t)target->vz + (uint32_t)((int32_t)((uint32_t)(face->normal.vz >> 3) * scale) >> xz_shift));
}
