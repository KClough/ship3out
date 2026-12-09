/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "racer_feedback.h"
#include "sound_geometry.h"
#include "surface_contact.h"

/* (normal * scale) >> shift with retail's wrapping multiply. */
static int32_t push(int16_t normal, uint32_t scale, unsigned shift)
{
    return (int32_t)((uint32_t)normal * scale) >> shift;
}

void ship_surface_contact(Ship *ship, const TrackFace *face, int32_t contact, const ShipSurfaceContact *in)
{
    if (contact >= 31) {
        return;
    }
    if (ship->ship_index > 14)
        abort();
    const unsigned xz_shift = ((uint32_t)in->physics_shift + 6u) & 31u;
    const unsigned y_shift = ((uint32_t)in->physics_shift + 8u) & 31u;
    VECTOR *vel = &ship->vel;
    if (contact > 0) {
        const uint32_t scale = (uint32_t)in->speed_scale * (in->wrecks[ship->ship_index] > 0 ? 10u : 77u);
        vel->vx = (int32_t)((uint32_t)vel->vx + (uint32_t)ship_motion_delta(in->step, push(face->normal.vx, scale, xz_shift)));
        vel->vy = (int32_t)((uint32_t)vel->vy + (uint32_t)ship_motion_delta(in->step, push(face->normal.vy, scale, y_shift)));
        vel->vz = (int32_t)((uint32_t)vel->vz + (uint32_t)ship_motion_delta(in->step, push(face->normal.vz, scale, xz_shift)));
        return;
    }
    if (in->step.count <= 1 || vel->vy > 0) {
        ship_racer_feedback_effect(&in->racers[ship->ship_index].feedback, 0x8000, 1, 0xe6);
        ship_sound_position_play(in->sound, in->spatial, 5, 1, ship->pos, in->first, 0x1180);
        if (in->second)
            ship_sound_position_play(in->sound, in->spatial, 5, 1, ship->pos, in->second, 0x1180);
    }
    const int32_t before[3] = {vel->vx, vel->vy, vel->vz};
    vel->vx = (int32_t)((uint32_t)vel->vx - (uint32_t)(vel->vx >> 3));
    if (vel->vy > 0)
        vel->vy = (int32_t)(0u - (uint32_t)(vel->vy >> 2));
    vel->vz = (int32_t)((uint32_t)vel->vz - (uint32_t)(vel->vz >> 3));
    const uint32_t scale = (uint32_t)in->speed_scale * 77u;
    const int16_t normal[3] = {face->normal.vx, face->normal.vy, face->normal.vz};
    int32_t *axis[3] = {&vel->vx, &vel->vy, &vel->vz};
    const unsigned shift[3] = {xz_shift, y_shift, xz_shift};
    const double fraction = ship_motion_relaxation(in->step, 1.0 / 8);
    for (unsigned a = 0; a < 3; ++a) {
        const uint32_t support = (uint32_t)push(normal[a], scale, shift[a]);
        const int32_t depth = (int32_t)((uint32_t)normal[a] * (uint32_t)contact) >> 4;
        const uint32_t correction = (uint32_t)((int32_t)((uint32_t)depth * scale) >> shift[a]);
        if (a == 1)
            *axis[a] = (int32_t)((uint32_t)*axis[a] + (uint32_t)ship_motion_delta(in->step, (int32_t)(support - correction)));
        else {
            const int32_t delta = (int32_t)((uint32_t)*axis[a] - (uint32_t)before[a] + support - correction);
            *axis[a] = (int32_t)((uint32_t)before[a] + (uint32_t)ship_motion_quantize(in->step, delta * fraction));
        }
    }
    if (vel->vy < -0x3e80)
        vel->vy = -0x3e80;
}
