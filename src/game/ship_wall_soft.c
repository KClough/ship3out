/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "racer_effects.h"
#include <math.h>

void ship_wall_soft(Ship *ship, const TrackFace *face, int32_t distance,
                    Racer *racers, int32_t selected, int16_t levels[2], bool substepped)
{
    const int32_t depth = (int32_t)(0u - (uint32_t)distance);
    if (substepped) {
        /* A glancing contact blocks motion into the wall, without adding a
         * rebound or slowing the slide along it. Wall contact moves the probes
         * out of the surface separately. */
        const double x = face->normal.vx, y = face->normal.vy, z = face->normal.vz;
        const double inward = x * ship->vel.vx + y * ship->vel.vy + z * ship->vel.vz;
        if (inward < 0) {
            const double scale = inward / (x * x + y * y + z * z);
            ship->vel.vx = lround(ship->vel.vx - x * scale);
            ship->vel.vy = lround(ship->vel.vy - y * scale);
            ship->vel.vz = lround(ship->vel.vz - z * scale);
        }
    } else if (depth >= SHIP_WALL_DEEP_SIDE) {
        ship->vel.vx = (int32_t)((uint32_t)ship->vel.vx +
            (uint32_t)((int32_t)((uint32_t)(int32_t)face->normal.vx * (uint32_t)depth) / 120));
        ship->vel.vy = (int32_t)((uint32_t)ship->vel.vy +
            (uint32_t)((int32_t)((uint32_t)(int32_t)face->normal.vy * (uint32_t)depth) / 240));
        int32_t dz = (int32_t)((uint32_t)(int32_t)face->normal.vz * (uint32_t)depth) / 120;
        ship->pos.vx = (int32_t)((uint32_t)ship->pos.vx + (uint32_t)(ship->vel.vx >> 6));
        ship->pos.vy = (int32_t)((uint32_t)ship->pos.vy + (uint32_t)(ship->vel.vy >> 6));
        ship->vel.vz = (int32_t)((uint32_t)ship->vel.vz + (uint32_t)dz);
        ship->pos.vz = (int32_t)((uint32_t)ship->pos.vz + (uint32_t)(ship->vel.vz >> 6));
    } else {
        ship->vel.vx = (int32_t)((uint32_t)ship->vel.vx + (uint32_t)(int32_t)face->normal.vx);
        ship->vel.vy = (int32_t)((uint32_t)ship->vel.vy + (uint32_t)(face->normal.vy >> 1));
        ship->vel.vz = (int32_t)((uint32_t)ship->vel.vz + (uint32_t)(int32_t)face->normal.vz);
    }
    if (!ship_racer_type_zero_mode_zero(racers, ship->ship_index)) {
        unsigned slot = ship->ship_index != selected;
        if (levels[slot] < 200)
            levels[slot] += 100;
        if (levels[slot] > 200)
            levels[slot] = 200;
    }
    ship_racer_feedback_request(&racers[ship->ship_index].feedback, 5, 1);
}
