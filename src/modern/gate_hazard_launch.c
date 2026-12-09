/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "gate_hazard.h"
#include "effects.h"
#include "gte_math.h"
#include "record_models.h"
#include "ship_geometry.h"
#include "weapon_dispatch.h"
#include "ship_abort.h"

void ship_gate_hazard_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipGateHazard *in = weapons->gate_hazard;
    const Circuit *circuit = in->circuit;
    Position *gate = in->gate;
    const TrackFace *face = &circuit->faces[record->section->face];
    while (!(face->flags & 1))
        ++face;
    if (record->kind_data[0] & 2)
        ++face;
    const TrackPoint *p0 = &circuit->points[face->point[0]];
    const TrackPoint *p1 = &circuit->points[face->point[1]];
    const TrackPoint *p2 = &circuit->points[face->point[2]];
    const uint32_t dx = (uint32_t)p1->vx - (uint32_t)p2->vx, dy = (uint32_t)p1->vy - (uint32_t)p2->vy,
                   dz = (uint32_t)p1->vz - (uint32_t)p2->vz;
    const int32_t edge = (int32_t)ship_square_root0(in->gte, (int32_t)(dx * dx + dy * dy + dz * dz));
    if (!edge)
        abort(); /* retail divides the normal by it (break 7) */
    gate->full_scale = edge;
    gate->normal.vx = (int16_t)((int32_t)(((uint32_t)p1->vx - (uint32_t)p0->vx) << 12) / edge);
    gate->normal.vy = (int16_t)((int32_t)(((uint32_t)p1->vy - (uint32_t)p0->vy) << 12) / edge);
    gate->normal.vz = (int16_t)((int32_t)(((uint32_t)p1->vz - (uint32_t)p0->vz) << 12) / edge);
    gate->scale = 1;
    ship_gate_grid(gate, circuit, face);
    MATRIX *basis = (MATRIX *)weapons->entries[1].node->transform;
    ship_effect_face_basis(in->gte, (int16_t *)basis->m, circuit->points, face);
    record->callback = ship_gate_hazard_update;
    record->notify = ship_gate_hazard_draw;
}
