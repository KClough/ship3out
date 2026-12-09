/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_SHIP_APPEARANCE_H
#define SHIP_MODERN_SHIP_APPEARANCE_H
#include "wipe/gte.h"
#include "ship.h"
#include "object_header.h"

/* Local Y angles of the two airbrake meshes, including bank-induced trim. */
static inline void ship_airbrake_angles(const Ship *ship, int16_t angles[2])
{
    const int32_t left = (uint16_t)ship->left_airbrake, right = (uint16_t)ship->right_airbrake;
    angles[0] = 4 * left - right + (ship->angle[2] >> 1);
    angles[1] = 4 * right - left - (ship->angle[2] >> 1);
    for (unsigned side = 0; side < 2; ++side) {
        if (angles[side] > 1024) angles[side] = 1024;
        if (angles[side] < -1024) angles[side] = -1024;
    }
    angles[0] = -angles[0];
}

/* 8012f0e0. RGB only; alpha and neighbouring bytes survive. */
void ship_colour(const Ship *,int32_t timer,int16_t phase,int32_t frame,uint8_t rgb[3]);
/* 8012f37c. The model owns its transform; preserves all GTE effects. */
void ship_model_place(Gte *,Ship *,ObjectHeader *);
#endif
