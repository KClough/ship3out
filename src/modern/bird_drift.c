/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "collision_vectors.h"
#include "effects.h"
#include "ship_abort.h"
#include <string.h>
void ship_bird_drift(ShipBirds *birds, BirdEntry *bird)
{
    if (bird->group_id != -1) {
        if (bird->movement_kind != 0) {
            if (bird->group_id < 0 || bird->group_id >= birds->count)
                abort();
            const BirdEntry *leader = &birds->entries[bird->group_id];
            bird->steering_x = leader->heading_x;
            bird->steering_y = leader->heading_y;
            bird->steering_z = leader->heading_z;
        }
        return;
    }
    if (bird->movement_kind != 1)
        return;
    const Section *section = bird->section, *next = section->next;
    VECTOR d = {(int32_t)((uint32_t)next->pos[0] - (uint32_t)section->pos[0]),
                (int32_t)((uint32_t)next->pos[1] - (uint32_t)section->pos[1]),
                (int32_t)((uint32_t)next->pos[2] - (uint32_t)section->pos[2]), 0};
    const int32_t length = ship_vector_magnitude(d, birds->gte);
    if (length == 0)
        abort();
    const uint32_t speed = (uint32_t)(int32_t)bird->flight_speed_scale;
    const int32_t vx = (int32_t)((uint32_t)d.vx * speed) / length;
    const int32_t vy = (int32_t)((uint32_t)d.vy * speed) / length;
    const int32_t vz = (int32_t)((uint32_t)d.vz * speed) / length;
    bird->heading_x = vx;
    bird->heading_y = vy;
    bird->heading_z = vz;
    VECTOR position = {bird->x, bird->y, bird->z, 0};
    memcpy(&position.pad, bird->position_pad, sizeof position.pad);
    bird->section = ship_effect_walk_section(bird->section, position, birds->walk_mode);
    bird->steering_x = vx;
    bird->steering_y = vy;
    bird->steering_z = vz;
}
