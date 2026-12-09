/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_SURFACE_CONTACT_H
#define SHIP_MODERN_SURFACE_CONTACT_H
#include "racer.h"
#include "ship.h"
#include "sound_spatial.h"
#include "sound_state.h"
#include "track.h"
#include "view.h"
#include <stdint.h>
#include "motion_step.h"

/* Inputs of the surface contact 800ec654. first is the viewed racer's
 * camera (801910e0[8019be44].camera); second is 8018ae98's when DAT_8018ae94
 * is nonzero, else NULL. */
typedef struct {
    Racer *racers;                  /* 801910e0: feedback lanes (80134ce8) */
    const int32_t *wrecks;          /* 801e9da4 */
    ShipSoundState *sound;
    const ShipSoundSpatial *spatial;
    const ViewCamera *first, *second;
    int32_t speed_scale;            /* 80173af8 */
    int32_t physics_shift;          /* 80173afc */
    ShipMotionStep step;
} ShipSurfaceContact;

/* 800ec654: contact >= 31 does nothing. With xz = physics_shift + 6 and
 * y = physics_shift + 8 (shift counts & 31), products wrap and shifts are
 * arithmetic:
 * - 1..30: velocity += (normal * scale) >> shift per axis, where scale is
 *   speed_scale * 10 while the ship's wreck counter is positive, else * 77.
 * - <= 0: the ship's racer feedback lane gets effect 0x8000, priority 1,
 *   payload 0xe6 (80134ce8). Sample 5 plays at the ship's position with
 *   pitch 1 and gain 0x1180 from first, then from second when non-NULL
 *   (80136d0c). Velocity x and z lose v >> 3, and a positive y becomes
 *   -(y >> 2). Each axis then gains (normal * f) >> shift with
 *   f = speed_scale * 77, and loses (((normal * contact) >> 4) * f) >> shift.
 *   y below -0x3e80 becomes -0x3e80.
 * Below 31, a ship_index above 14 aborts: retail would index past the 15
 * racers or wreck counters. */
void ship_surface_contact(Ship *, const TrackFace *, int32_t contact, const ShipSurfaceContact *);
#endif
