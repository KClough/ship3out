/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_player.h"
#include "effects.h"
#include "gte_math.h"
#include "transform_ops.h"
#include <libgte.h>
#include "ship_abort.h"

void ship_camera_countdown(const ShipCameraStart *state, ViewCamera *camera, Racer *racer, Gte *gte)
{
    if (racer->ship_index >= 15) abort();
    Ship *ship = &state->ships[racer->ship_index];
    Section *section = ship->section;
    for (unsigned i = 0, count = state->mode == 1 ? 4 : 10; i < count; ++i)
        section = section->next;
    int32_t position[3] = {section->pos[0], (int32_t)((uint32_t)section->pos[1] - 800u), section->pos[2]};
    const int32_t target[3] = {ship->section->pos[0], (int32_t)((uint32_t)ship->pos.vy - 400u), ship->section->pos[2]};
    int32_t t = 200 - (ship->timer >> 1);
    int32_t parabola = (int32_t)((uint32_t)t * (uint32_t)t * (uint32_t)-5) >> 1;
    int32_t k = (int32_t)(0x6400u - (((uint32_t)t * 2u << 8) + (uint32_t)parabola));
    for (unsigned axis = 0; axis < 3; ++axis) {
        int32_t product = (int32_t)(((uint32_t)target[axis] - (uint32_t)position[axis]) * (uint32_t)k);
        position[axis] = (int32_t)((uint32_t)target[axis] - (uint32_t)((product / 100) >> 8));
    }
    if (camera->flag_1c) {
        camera->flag_1c = 0;
        camera->section = ship_circuit_nearest_section(state->circuit, gte, position);
    } else {
        camera->section = ship_effect_walk_section(camera->section,
            (VECTOR){position[0], position[1], position[2], 0}, state->section_mode);
    }
    const int32_t delta[3] = {
        (int32_t)((uint32_t)ship->pos.vx - (uint32_t)position[0]),
        (int32_t)((uint32_t)ship->pos.vy - (uint32_t)position[1]),
        (int32_t)((uint32_t)ship->pos.vz - (uint32_t)position[2])};
    int32_t distance = ship_square_root0(gte,
        (int32_t)((uint32_t)delta[0] * (uint32_t)delta[0] + (uint32_t)delta[2] * (uint32_t)delta[2]));
    ship_view_position(camera->object, (int32_t)(0u - (uint32_t)position[0]),
        (int32_t)(0u - (uint32_t)position[1]), (int32_t)(0u - (uint32_t)position[2]));
    camera->rot[0] = (int16_t)ratan2(delta[0], delta[2]);
    camera->rot[1] = (int16_t)ratan2(delta[1], distance);
    ship_transform_camera_rotation((TransformObject *)camera->object->rotation,
                                    camera->rot[1], camera->rot[0], 0);
    if ((ship->timer >> 1) - 100 < 4) {
        if (state->view == 0) {
            ship->flags = (ship->flags | 4u) & ~0x10000u;
            racer->f39c = state->attached;
        } else if (state->view == 2 && !state->alternate_blocked) {
            ship->flags |= 0x10004u;
            racer->f39c = state->alternate;
        } else {
            ship->flags &= ~0x10004u;
            racer->f39c = state->player;
        }
    }
}
