/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "wall_response.h"
#include <stdbool.h>

void ship_wall_collision(Ship *ship, const int16_t point[2], const ShipWallContact *in)
{
    const TrackPoint *a = &in->circuit->points[point[0]];
    const TrackPoint *b = &in->circuit->points[point[1]];
    const uint32_t dot = ((uint32_t)a->vx - (uint32_t)b->vx) * (uint32_t)ship->dir[0] +
                         ((uint32_t)a->vy - (uint32_t)b->vy) * (uint32_t)ship->dir[1] +
                         ((uint32_t)a->vz - (uint32_t)b->vz) * (uint32_t)ship->dir[2];
    if ((int32_t)dot < 0)
        ship->flags &= ~8u;
    else
        ship->flags |= 8;
    const int32_t position[3] = {ship->pos.vx, ship->pos.vy, ship->pos.vz};
    const int32_t side[3] = {ship->lateral_x >> 4, ship->lateral_y >> 4, ship->lateral_z >> 4};
    int32_t probe_words[4][3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        const uint32_t at = (uint32_t)position[axis], back = (uint32_t)(ship->dir[axis] >> 4);
        probe_words[0][axis] = position[axis];
        probe_words[1][axis] = (int32_t)(at + (uint32_t)(ship->dir[axis] >> 3));
        probe_words[2][axis] = (int32_t)(at - (uint32_t)side[axis] - back);
        probe_words[3][axis] = (int32_t)(at + (uint32_t)side[axis] - back);
    }
    VECTOR probe[4];
    for (unsigned i = 0; i < 4; ++i)
        probe[i] = (VECTOR){probe_words[i][0], probe_words[i][1], probe_words[i][2], 0};

    const Section *section = ship->section;
    const Section *other = NULL, *right = NULL, *left = NULL;
    int32_t mode = 1;
    if (section->flags & 0xc) {
        const bool forward = section->flags & 8;
        mode = 0;
        left = forward ? section->prev : section->next;
        other = forward ? section->next : section->prev;
        right = left;
        if (left->branch) {
            do right = right->prev; while (right->branch);
            do left = left->next; while (left->branch);
        }
    } else if (section->next->branch) {
        mode = 0;
        other = section->prev;
        right = section->next;
        left = section->next->branch;
    } else if (section->prev->branch) {
        mode = 0;
        other = section->next;
        right = section->prev;
        left = section->prev->branch;
    }
    if (other && ship_wall_contact(ship, probe, other, 0, in) == 1) return;
    if (right && ship_wall_contact(ship, probe, right, 0, in) == 1) return;
    if (left && ship_wall_contact(ship, probe, left, 0, in) == 1) return;
    if (ship_wall_contact(ship, probe, section, mode, in) != -1) return;
    if (!section->branch) return;
    if (ship_wall_contact(ship, probe, section->branch, 0, in) == 1) return;
    if (!section->next->branch) ship_wall_contact(ship, probe, section->next, 0, in);
    if (!section->prev->branch) ship_wall_contact(ship, probe, section->prev, 0, in);
}
