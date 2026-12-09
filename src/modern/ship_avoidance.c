/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include <stdbool.h>

static int16_t clamp_lateral(int16_t lateral, int16_t limit)
{
    if (limit < lateral)
        lateral = limit;
    if (lateral < -(int32_t)limit)
        lateral = (int16_t)(uint16_t)(0u - (uint16_t)limit);
    return lateral;
}

void ship_avoidance_steer(int32_t out[3], const ShipAvoidance *avoidance, Ship *ships,
                          int16_t index, int16_t rival)
{
    const Circuit *circuit = avoidance->circuit;
    const TrackFace *face = &circuit->faces[ships[index].section->face];
    while (!(face->flags & 1))
        ++face;
    int16_t rival_lateral, rival_limit, self_lateral, self_limit;
    ship_face_offsets(circuit, ships, rival, &rival_lateral, &rival_limit);
    ship_face_offsets(circuit, ships, index, &self_lateral, &self_limit);
    rival_lateral = clamp_lateral(rival_lateral, rival_limit);
    self_lateral = clamp_lateral(self_lateral, self_limit);
    if (ship_abs((int32_t)rival_lateral - self_lateral) >= 20) {
        ship_wander_edge(out, avoidance, face, index);
        return;
    }
    unsigned clearance = 0;
    if ((int16_t)(uint16_t)ship_abs(-(int32_t)rival_limit - rival_lateral) >= 21)
        clearance = 1;
    if ((int16_t)(uint16_t)((uint16_t)rival_limit - (uint16_t)rival_lateral) >= 21)
        clearance |= 2;
    bool forward;
    if (rival_lateral < self_lateral && (clearance & 2))
        forward = true;
    else if (self_lateral < rival_lateral && (clearance & 1))
        forward = false;
    else
        forward = rival_lateral < self_lateral;
    if (forward)
        ship_face_edge_forward(out, circuit, face);
    else
        ship_face_edge_reverse(out, circuit, face);
}
