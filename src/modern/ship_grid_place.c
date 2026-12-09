/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_construction.h"
#include <libgte.h>
#include "ship_abort.h"

void ship_grid_place(ShipRaceConstruction *state, int32_t index, Section *section,
                     int16_t alternate, int32_t slot)
{
    if ((uint32_t)index >= 15 || !section) abort();
    Ship *ship = &state->ships[index];
    ship->flags = 0x248;
    ship->grid_participant = 1;
    ship->ship_index = (uint8_t)index;
    ship->active = 0;
    ship->vel.vx = ship->vel.vy = ship->vel.vz = 0;
    for (unsigned i = 0; i < 3; ++i) {
        ship->acc[i] = 0;
        ship->angle[i] = 0;
        ship->rate[i] = 0;
    }
    ship->yaw_bias = ship->left_airbrake = ship->right_airbrake = 0;
    ship->speed = ship->thrust_scalar = ship->ship_class = ship->skip_ground_angles = 0;
    ship->pickup = ship->last_rolled_pickup = 0;
    ship->hover_force_coefficient = 64;
    ship->flags_ec &= 0x73;
    ship->target[0] = ship->target[1] = -1;
    ship->unknown_164 = -1;
    ship->unknown_150 = ship->autopilot_time_left = ship->unknown_156 = 0;
    ship->lap_number = ship->backward_crossing_debt = 0;
    ship->timer = 332;
    ship->race_time = 0;
    for (unsigned i = 0; i < 5; ++i) ship->lap_times[i] = 0;
    if (!state->resource_flags) ship->completed_lap_time = 0;
    ship->section = ship->last_section = section;

    const Circuit *circuit = state->circuit;
    int32_t face_index = section->face;
    if (face_index < 0) abort();
    while (face_index < circuit->face_count &&
           !(circuit->faces[face_index].flags & 1)) ++face_index;
    if (alternate) ++face_index;
    if (face_index < 0 || face_index >= circuit->face_count) abort();
    const TrackFace *face = &circuit->faces[face_index];
    int32_t a = face->point[0], b = face->point[2];
    if (a < 0 || a >= circuit->point_count || b < 0 || b >= circuit->point_count) abort();
    const TrackPoint *p = &circuit->points[a], *q = &circuit->points[b];
    const int32_t midpoint[3] = {
        (int32_t)((uint32_t)p->vx + (uint32_t)q->vx) >> 1,
        (int32_t)((uint32_t)p->vy + (uint32_t)q->vy) >> 1,
        (int32_t)((uint32_t)p->vz + (uint32_t)q->vz) >> 1};
    ship->pos.vx = (int32_t)((uint32_t)midpoint[0] + (uint32_t)(face->normal.vx * 75 >> 10));
    ship->pos.vy = (int32_t)((uint32_t)midpoint[1] + (uint32_t)(face->normal.vy * 75 >> 10));
    ship->pos.vz = (int32_t)((uint32_t)midpoint[2] + (uint32_t)(face->normal.vz * 75 >> 10));
    ship->lap_slot = section->route;
    if (section->route < 0 || section->route >= circuit->section_count) abort();
    int16_t position = state->laps[section->route].pos;
    ship->race_progress = ship->previous_lap_position = position;
    if (!section->next) abort();
    int32_t dx = (int32_t)((uint32_t)section->next->pos[0] - (uint32_t)section->pos[0]);
    int32_t dz = (int32_t)((uint32_t)section->next->pos[2] - (uint32_t)section->pos[2]);
    ship->angle[0] = (int16_t)(0u - (uint32_t)ratan2(dx, dz));
    switch ((uint32_t)state->track * 100u + (uint32_t)slot + 1u) {
    case 503: ship->angle[0] = -1024; break;
    case 1804: ship->angle[0] = 517; break;
    case 1504: ship->angle[0] = 157; break;
    case 2104: ship->angle[0] = -1735; break;
    case 1912: ship->angle[0] = -10; break;
    case 2108: ship->angle[0] = -1661; break;
    }
}
