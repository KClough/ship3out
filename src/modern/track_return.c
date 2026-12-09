/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <libgte.h>
#include "ship_abort.h"
#include "collision_vectors.h"
#include "effects.h"
#include "racer_effects.h"
#include "ship_control.h"

static int16_t halfword_add(int16_t value, int32_t delta)
{
    return (int16_t)(uint16_t)((uint32_t)(uint16_t)value + (uint32_t)delta);
}

void ship_track_return(Ship *ships, int32_t index, const volatile ControlState *control,
                       const ShipTrackReturn *in)
{
    if ((uint32_t)index > 14)
        abort();
    Ship *ship = &ships[index];
    Racer *racer = &in->racers[index];
    ship->flags |= 0x10;
    /* PAL 2X-8X: the thrust ramp splits its 19 over the update's steps. */
    const int32_t ramp = ship_motion_delta(in->step, 19);
    const uint32_t buttons = control->flags;
    if (buttons & 2) {
        const uint8_t amount = control->throttle_axis;
        int32_t limit = ship->base_max_thrust * amount / 200;
        if (ship->base_max_thrust < limit)
            limit = ship->base_max_thrust;
        if (amount > 0) {
            if (limit < ship->thrust_scalar) {
                ship->thrust_scalar = halfword_add(ship->thrust_scalar, -ramp);
            } else {
                int32_t step = limit - ship->thrust_scalar;
                if (step >= ramp)
                    step = ramp;
                ship->thrust_scalar = halfword_add(ship->thrust_scalar, step);
            }
        } else if (ship->thrust_scalar >= ramp) {
            ship->thrust_scalar = halfword_add(ship->thrust_scalar, -ramp);
        }
    } else {
        if (buttons & 0x4000)
            ship->thrust_scalar = halfword_add(ship->thrust_scalar, ramp);
        else if (ship->thrust_scalar >= ramp)
            ship->thrust_scalar = halfword_add(ship->thrust_scalar, -ramp);
        if (ship->thrust_scalar > ship->base_max_thrust)
            ship->thrust_scalar = ship->base_max_thrust;
    }

    if (ship->timer == 500) {
        Section *section = ship->section->prev->prev->prev->prev->next;
        for (unsigned tested = 0;;) {
            if (section->flags & 2) {
                section = section->next;
                break;
            }
            if (++tested >= 10)
                break;
            section = section->next;
        }
        ship->section = section;
        racer->target_section = section;
        racer->target[0] = section->pos[0];
        racer->target[1] = (int32_t)((uint32_t)section->pos[1] - 500u);
        racer->target[2] = section->pos[2];
        ship->vel.vx = ship->vel.vy = ship->vel.vz = 0;
        ship->timer = (int32_t)((uint32_t)ship->timer - (uint32_t)in->speed_scale);
    }

    const Section *const target = racer->target_section;
    if (!target)
        abort();
    if (ship->flags & 1) {
        VECTOR toward = {(int32_t)((uint32_t)racer->target[0] - (uint32_t)ship->pos.vx),
                         (int32_t)((uint32_t)racer->target[1] - (uint32_t)ship->pos.vy),
                         (int32_t)((uint32_t)racer->target[2] - (uint32_t)ship->pos.vz), 0};
        ship_effect_normalize(in->gte, &toward);
        ship->vel.vx = (int32_t)((uint32_t)toward.vx << 1);
        ship->vel.vy = (int32_t)((uint32_t)toward.vy << 1);
        ship->vel.vz = (int32_t)((uint32_t)toward.vz << 1);
        const Section *next = target->next;
        const int32_t dx = (int32_t)((uint32_t)next->pos[0] - (uint32_t)target->pos[0]);
        const int32_t dz = (int32_t)((uint32_t)next->pos[2] - (uint32_t)target->pos[2]);
        int16_t rate = (int16_t)(uint16_t)(0u - (uint32_t)ratan2(dx, dz) - (uint16_t)ship->angle[0]);
        if (rate > 2048)
            rate = (int16_t)(rate - 4096);
        else if (rate < -2048)
            rate = (int16_t)(rate + 4096);
        ship->rate[0] = rate;
        /* Substeps turn over PAL's 1/16 relaxation curve. */
        ship->angle[0] = (int16_t)ship_angle_fold(
            halfword_add(ship->angle[0], ship_motion_turn(in->step, rate >> 4, rate / 16.0, 1.0 / 16)));
    }

    ship->pos.vx = (int32_t)((uint32_t)ship->pos.vx + (uint32_t)ship_motion_delta(in->step, ship->vel.vx >> 5));
    ship->pos.vy = (int32_t)((uint32_t)ship->pos.vy + (uint32_t)ship_motion_delta(in->step, ship->vel.vy >> 5));
    ship->pos.vz = (int32_t)((uint32_t)ship->pos.vz + (uint32_t)ship_motion_delta(in->step, ship->vel.vz >> 5));
    const VECTOR distance = {(int32_t)((uint32_t)ship->pos.vx - (uint32_t)racer->target[0]),
                             (int32_t)((uint32_t)ship->pos.vy - (uint32_t)racer->target[1]),
                             (int32_t)((uint32_t)ship->pos.vz - (uint32_t)racer->target[2]), 0};
    /* PAL subtracts the floored shift, so the substep relaxation floors
     * the same way round and keeps PAL's dead zone. */
    ship->angle[1] = halfword_add(ship->angle[1],
        -ship_motion_turn(in->step, ship->angle[1] >> 3, ship->angle[1] / 8.0, 1.0 / 8));
    ship->angle[2] = halfword_add(ship->angle[2],
        -ship_motion_turn(in->step, ship->angle[2] >> 5, ship->angle[2] / 32.0, 1.0 / 32));
    if ((ship->flags & 1) && ship_vector_magnitude(distance, in->gte) < 800) {
        ship->handler = in->player;
        ship->flags &= ~1u;
        ship->timer = (int32_t)(75u << ((uint32_t)in->physics_shift & 31u));
    }
    ship->speed = 0;
    if (ship_racer_type_zero_mode_one(in->racers, index)) {
        if ((uint32_t)in->viewed > 14)
            abort();
        ship_racer_reset_flags(in->racers, in->viewed);
    }
}
