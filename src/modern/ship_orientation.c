/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "racer_effects.h"
#include "gte_state.h"
#include <libgte.h>
void ship_orientation(Ship *ships, const Racer *racers, const ShipListEntry *order,
                      int32_t count, int32_t selected, int32_t race_mode,
                      const Circuit *circuit, Gte *gte)
{
    Gte *previous = ship_psyz_gte_bind(gte);
    for (int32_t i = 0; i < count; ++i) {
        int16_t index = order[i].ship_index;
        Ship *ship = &ships[index];
        int16_t sx = rsin(ship->angle[0]), cx = rcos(ship->angle[0]);
        int16_t sy = rsin(ship->angle[1]), cy = rcos(ship->angle[1]);
        int16_t sz = rsin(ship->angle[2]), cz = rcos(ship->angle[2]);
        ship->dir[0] = -((sx * cy) >> 12);
        ship->dir[2] = (cx * cy) >> 12;
        ship->lateral_x = ((cx * cz) >> 12) + ((((sx * sz) >> 12) * sy) >> 12);
        ship->dir[1] = -sy;
        ship->lateral_y = -(sz * cy) >> 12;
        ship->lateral_z = ((sx * cz) >> 12) - ((((cx * sy) >> 12) * sz) >> 12);
        VECTOR direction = {ship->dir[0], ship->dir[1], ship->dir[2], 0};
        VECTOR lateral = {ship->lateral_x, ship->lateral_y, ship->lateral_z, 0};
        VECTOR up;
        OuterProduct12(&direction, &lateral, &up);
        VectorNormal(&up, &up);
        ship->up_axis[0] = up.vx; ship->up_axis[1] = up.vy; ship->up_axis[2] = up.vz;
        ship->last_section = ship->section;
        /* Retail path: 0 type zero, 1 not selected, 2/3 selected in/out of mode 1. */
        const unsigned path = ship_racer_type_zero(racers, index) ? 0
            : index != selected ? 1 : race_mode == 1 ? 2 : 3;
        if (path == 0 || path == 2)
            ship_section_containing(ship, circuit, gte);
        else ship_section_nearest(ship, gte);
        ship->lap_slot = ship->section->route;
        const TrackFace *face = &circuit->faces[ship->section->face];
        while (!(face->flags & 1)) ++face;
        const TrackPoint *a = &circuit->points[face->point[0]], *b = &circuit->points[face->point[3]];
        uint32_t x = (uint32_t)a->vx - (uint32_t)b->vx;
        uint32_t y = (uint32_t)a->vy - (uint32_t)b->vy;
        uint32_t z = (uint32_t)a->vz - (uint32_t)b->vz;
        int32_t dot = (int32_t)(((uint32_t)ship->section->pos[0] - (uint32_t)ship->pos.vx) * x +
            ((uint32_t)ship->section->pos[1] - (uint32_t)ship->pos.vy) * y +
            ((uint32_t)ship->section->pos[2] - (uint32_t)ship->pos.vz) * z);
        if (dot > 0) ship->flags |= 0x20;
        else ship->flags &= ~0x20u;
    }
    ship_psyz_gte_bind(previous);
}
