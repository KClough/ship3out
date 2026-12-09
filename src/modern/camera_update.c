/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_update.h"
#include "effects.h"
#include "gte_math.h"
#include "transform_ops.h"
#include <libgte.h>
#include <math.h>
#include "ship_abort.h"

void ship_camera_update(ShipCameraUpdate *state, ViewCamera *camera,
                         const Racer *racer, Gte *gte)
{
    ShipCameraBlend *blend = state->blend;
    if (racer->ship_index >= 15) abort();
    const Ship *ship = &blend->ships[racer->ship_index];
    CircuitView *first = &blend->route->views[0];
    int32_t mode;
    if (!state->enabled) {
        mode = -1;
    } else if (!racer->destroyed && (first->limit == -1 ||
               (int32_t)((uint32_t)blend->clock - (uint32_t)first->limit) < 196) &&
               first->mode == 1) {
        mode = 0;
    } else {
        if (!ship->section || ship->section->route < 0 ||
            (size_t)ship->section->route >= state->route_count) abort();
        mode = state->route_modes[ship->section->route];
    }
    ShipSoundTracking *tracking = &state->tracking[racer->ship_index != blend->selected];
    if (tracking->camera_mode != mode) {
        tracking->changed = 1;
        tracking->camera_mode = (int16_t)mode;
    }
    TransformObject *transform = (TransformObject *)camera->object->rotation;
    if (mode == -1) {
        ship_camera_attached(camera, racer, blend->ships);
        if (state->rotation) {
            const MATRIX *basis = (const MATRIX *)transform;
            for (unsigned a = 0; a < 3; ++a)
                for (unsigned k = 0; k < 3; ++k) state->rotation[a * 3 + k] = basis->m[a][k];
        }
    } else {
        if ((uint32_t)mode >= CIRCUIT_VIEW_COUNT) abort();
        int32_t start[3], target[3], unused[3], roll;
        ship_camera_blend(blend, start, target, unused, &roll, ship, mode, gte);
        int32_t delta[3];
        for (unsigned axis = 0; axis < 3; ++axis)
            delta[axis] = (int32_t)((uint32_t)target[axis] - (uint32_t)start[axis]);
        uint32_t x = (uint32_t)(delta[0] >> 3), z = (uint32_t)(delta[2] >> 3);
        int32_t horizontal = (int32_t)(ship_square_root0(gte, (int32_t)(x * x + z * z)) * 8u);
        camera->rot[0] = (int16_t)ratan2(delta[0], delta[2]);
        camera->rot[1] = (int16_t)ratan2(delta[1], horizontal);
        camera->rot[2] = (int16_t)roll;
        ship_transform_rotation(transform, (int16_t)roll, camera->rot[1], camera->rot[0]);
        if (state->rotation) {
            const double ground = hypot((double)delta[0], delta[2]);
            const double length = hypot(ground, delta[1]);
            const double sx = ground ? delta[0] / ground : 0;
            const double cx = ground ? delta[2] / ground : 1;
            const double sy = length ? delta[1] / length : 0;
            const double cy = length ? ground / length : 1;
            const double sz = rsin(roll), cz = rcos(roll);
            const double p = sz * sy, f = cz * sy;
            const float rotation[9] = {
                cx * cz - p * sx, sz * cy, -sx * cz - p * cx,
                -sz * cx - f * sx, cz * cy, sz * sx - f * cx,
                4096 * cy * sx, 4096 * sy, 4096 * cy * cx,
            };
            for (unsigned k = 0; k < 9; ++k) state->rotation[k] = rotation[k];
        }
        ship_view_position(camera->object, (int32_t)(0u - (uint32_t)start[0]),
            (int32_t)(0u - (uint32_t)start[1]), (int32_t)(0u - (uint32_t)start[2]));
        if (tracking->changed) {
            camera->section = ship_circuit_nearest_section(state->circuit, gte, start);
        } else {
            camera->section = ship_effect_walk_section(camera->section,
                (VECTOR){start[0],start[1],start[2],0}, state->section_mode);
        }
    }
    transform->transform_dirty = 1;
}
