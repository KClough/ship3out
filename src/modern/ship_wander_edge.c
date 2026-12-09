/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "camera_simulation.h"
#include "racer_effects.h"

void ship_wander_edge(int32_t out[3], const ShipAvoidance *avoidance,
                      const TrackFace *face, int32_t index)
{
    int32_t *wander = &avoidance->wander[index];
    const int32_t peek = ship_random_peek(avoidance->random_a, avoidance->random_b);
    const ShipMotionStep at = avoidance->step;
    if (!ship_racer_type_zero(avoidance->racers, index) && (peek & 0x7f) == 4 &&
        (at.count <= 1 || (uint32_t)(peek >> 7) % at.count == at.phase)) {
        const int32_t step = ship_random_offset_peek(avoidance->random_a, avoidance->random_b) & 0xff;
        *wander = *wander > 0 ? -step : step;
        if (ship_racer_type_zero(avoidance->racers, index))
            *wander /= 2;
    }
    int32_t half[3];
    ship_face_edge_reverse(half, avoidance->circuit, face);
    for (unsigned i = 0; i < 3; ++i)
        out[i] = (int32_t)((uint32_t)half[i] * (uint32_t)*wander) >> 8;
}
