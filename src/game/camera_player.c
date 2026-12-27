/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "camera_player.h"
#include "ship_physics.h"
#include "collision_vectors.h"
#include "effects.h"
#include "transform_ops.h"
#include "gte_native.h"
#include "ship_abort.h"

void ship_camera_player_step(ViewCamera *camera, Racer *racer, const Ship *ships,
                             int32_t section_mode, Gte *gte, ShipMotionStep step)
{
    if (racer->ship_index >= 15) abort();
    const Ship *ship = &ships[racer->ship_index];
    int32_t position[3] = {
        (int32_t)((uint32_t)ship->pos.vx - (uint32_t)(ship->dir[0] >> 2)),
        (int32_t)((uint32_t)ship->pos.vy - (uint32_t)(ship->dir[1] >> 2) - 200u),
        (int32_t)((uint32_t)ship->pos.vz - (uint32_t)(ship->dir[2] >> 2))};
    Section *section = ship_effect_walk_section(camera->section,
        (VECTOR){position[0], position[1], position[2], 0}, section_mode);
    camera->section = section;
    VECTOR projected;
    ship_section_projection(&projected, (VECTOR){position[0], position[1], position[2], 0},
                             section->next->pos, section->pos, gte);
    const int32_t center[3] = {projected.vx, projected.vy, projected.vz};
    int32_t scaled[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        int32_t product = (int32_t)(((uint32_t)position[axis] - (uint32_t)center[axis]) * 77u);
        scaled[axis] = product >> 6;
        const int16_t before = camera->lag[axis];
        int16_t lag = (int16_t)((uint32_t)(int32_t)before - (uint32_t)(product >> 12));
        /* 8014b6a4(...,3) truncates toward zero. */
        lag = (int16_t)(lag - lag / 8);
        camera->lag[axis] = (int16_t)((uint32_t)(int32_t)before +
            (uint32_t)ship_motion_damping(step, (int32_t)lag - before, 1.0 / 8));
        position[axis] = (int32_t)((uint32_t)position[axis] + (uint32_t)(int32_t)camera->lag[axis]);
    }
    int32_t length = ship_vector_magnitude((VECTOR){scaled[0], scaled[1], scaled[2], 0}, gte);
    const int32_t offset = racer->camera_sink;
    const int32_t gained = (int32_t)((uint32_t)offset + (uint32_t)(length >> 7));
    const int32_t delta = (int32_t)((uint32_t)gained - (uint32_t)(gained >> 4) - (uint32_t)offset);
    racer->camera_sink = (int32_t)((uint32_t)offset + (uint32_t)ship_motion_damping(step, delta, 1.0 / 16));
    position[1] = (int32_t)((uint32_t)position[1] - (uint32_t)racer->camera_sink);
    ship_view_position(camera->object, (int32_t)(0u - (uint32_t)position[0]),
        (int32_t)(0u - (uint32_t)position[1]), (int32_t)(0u - (uint32_t)position[2]));
    camera->rot[1] = (int16_t)-ship->angle[1];
    camera->rot[2] = 0;
    camera->rot[0] = (int16_t)-ship->angle[0];
    ship_transform_camera_rotation((TransformObject *)camera->object->rotation,
                                    camera->rot[1], camera->rot[0], 0);
}

void ship_camera_player(ViewCamera *camera, Racer *racer, const Ship *ships, int32_t section_mode, Gte *gte)
{
    ship_camera_player_step(camera, racer, ships, section_mode, gte, (ShipMotionStep){0});
}

void ship_camera_alternate(ViewCamera *camera, const Racer *racer, const Ship *ships,
                            CameraTracking *history, Gte *gte)
{
    ship_camera_alternate_step(camera, racer, ships, history, gte, (ShipMotionStep){0});
}

void ship_camera_alternate_step(ViewCamera *camera, const Racer *racer, const Ship *ships,
                                 CameraTracking *history, Gte *gte, ShipMotionStep step)
{
    if (racer->ship_index >= 15) abort();
    const Ship *ship = &ships[racer->ship_index];
    camera->section = ship->section;
    /* 800ea870's discarded up vector has no state or GTE effects. */
    int32_t target[3] = {ship->pos.vx, ship->pos.vy, ship->pos.vz};
    const int32_t velocity[3] = {ship->vel.vx, ship->vel.vy, ship->vel.vz};
    unsigned acceleration_shift = ship->flags_ec & 0x2010 ? 1 : 2;
    unsigned offset_shift = ship->flags_ec & 0x2010 ? 1 : 3;
    for (unsigned axis = 0; axis < 3; ++axis) {
        target[axis] = (int32_t)((uint32_t)target[axis] - (uint32_t)(ship->dir[axis] >> 3) -
            ((uint32_t)(ship->up_axis[axis] >> 5) - (uint32_t)(ship->up_axis[axis] >> 6)));
        const int32_t change = (int32_t)((uint32_t)history->previous_velocity[axis] - (uint32_t)velocity[axis]);
        int32_t offset;
        if (step.count <= 1) {
            history->velocity_delta[axis] = change;
            int32_t sum = (int32_t)((uint32_t)history->velocity_accumulator[axis] +
                                    (uint32_t)history->velocity_delta[axis]);
            history->velocity_accumulator[axis] = (int32_t)((uint32_t)sum -
                                                 (uint32_t)(sum >> acceleration_shift));
            sum = (int32_t)((uint32_t)history->lag_offset[axis] +
                             (uint32_t)(history->velocity_accumulator[axis] >> 8));
            offset = (int32_t)((uint32_t)sum - (uint32_t)(sum >> offset_shift));
        } else {
            /* A step's velocity change, as the whole update's drive; both
             * stages relax over PAL's curve toward PAL's equilibrium. */
            history->velocity_delta[axis] = (int32_t)((uint32_t)change * step.count);
            history->velocity_accumulator[axis] += ship_motion_quantize(step, ship_motion_relax(step,
                history->velocity_accumulator[axis], history->velocity_delta[axis], 1.0 / (1u << acceleration_shift)));
            offset = history->lag_offset[axis] + ship_motion_quantize(step, ship_motion_relax(step,
                history->lag_offset[axis], history->velocity_accumulator[axis] / 256.0, 1.0 / (1u << offset_shift)));
        }
        history->lag_offset[axis] = offset;
        gte_write_data(gte, 9 + axis, (uint32_t)offset * (uint32_t)offset);
    }
    gte_execute(gte, SHIP_GTE_SQR0);
    int32_t distance = (int32_t)(gte_read_data(gte, 25) + gte_read_data(gte, 26) +
                                 gte_read_data(gte, 27));
    if (distance >= 0x4001) {
        for (unsigned axis = 0; axis < 3; ++axis) {
            history->velocity_delta[axis] = 0;
            history->velocity_accumulator[axis] =
                (int32_t)(0u - (uint32_t)history->lag_offset[axis]) >> 1;
        }
    }
    ship_view_position(camera->object,
        (int32_t)(0u - ((uint32_t)history->lag_offset[0] + (uint32_t)target[0])),
        (int32_t)(0u - ((uint32_t)history->lag_offset[1] + (uint32_t)target[1])),
        (int32_t)(0u - ((uint32_t)history->lag_offset[2] + (uint32_t)target[2])));
    for (unsigned axis = 0; axis < 3; ++axis) camera->rot[axis] = (int16_t)-ship->angle[axis];
    ship_transform_rotation((TransformObject *)camera->object->rotation,
                             camera->rot[2], camera->rot[1], camera->rot[0]);
    for (unsigned axis = 0; axis < 3; ++axis) history->previous_velocity[axis] = velocity[axis];
}
