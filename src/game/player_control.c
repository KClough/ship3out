/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "player_control.h"
#include "racer_effects.h"
#include "racer_feedback.h"
#include "ship_control.h"
#include "sound_effects.h"
#include <stdbool.h>
#include <stdio.h>
#include "ship_abort.h"

static int32_t mul(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }
static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t sub(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }
static int32_t sra(int32_t v, int32_t n) { return v >> (n & 31); }
static int32_t sll(int32_t v, int32_t n) { return (int32_t)((uint32_t)v << (n & 31)); }

static void feedback(Ship *ship, const ShipDamage *damage, int32_t value, int32_t payload)
{
    if (ship->ship_index > 14) {
        fprintf(stderr, "ship_player_control: ship_index %u is past the 15 racers; retail reads other game memory for feedback\n",
                (unsigned)ship->ship_index);
        abort();
    }
    ship_racer_feedback_effect(&damage->racers[ship->ship_index].feedback, value, 1, payload);
}

static int32_t digital_rate(int32_t rate, int direction, int32_t gain)
{
    if (direction) return add(rate, direction * (uint32_t)gain);
    if (rate > 0) rate = (int16_t)sub(rate, gain);
    else if (rate < 0) rate = (int16_t)add(rate, gain);
    return sub(0, gain) < rate && rate < gain ? 0 : rate;
}

void ship_player_control(Ship *ships, int32_t index, const volatile ControlState *control,
                         const ShipPlayerControl *in)
{
    if ((uint32_t)index > 14) {
        fprintf(stderr, "ship_player_control: index %d is past the 15 ships and wreck counters; retail reads other game memory\n", (int)index);
        abort();
    }
    Ship *ship = &ships[index];
    const ShipPhysics *physics = in->physics;
    const ShipDamage *damage = in->damage;
    const int32_t scale = physics->surface.speed_scale, shift = physics->surface.physics_shift;
    const ShipMotionStep motion = physics->surface.step;
    const bool checkpoint = motion.phase == 0;
    const int16_t step = (int16_t)sra(mul(scale, 19), shift);
    const ShipDrive idle = {ship->thrust_scalar, {ship->left_airbrake, ship->right_airbrake}};
    if (damage->wrecks[index] != -1) {
        if (ship->active == 0) ship_physics_step(ship, idle, physics);
        return;
    }
    if (ship->flags_ec & 0x8000) {
        return;
    }
    const bool parked = !(ship->flags & 0x40);
    int32_t *vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    if (parked) {
        for (unsigned a = 0; a < 3; ++a) {
            *vel[a] = sub(*vel[a], *vel[a] >> 1);
            ship->rate[a] = (int16_t)sub(ship->rate[a], ship->rate[a] >> 1);
        }
        ship->active = 0;
        ship->thrust_scalar = 0;
        ship_physics_step(ship, (ShipDrive){.brakes = idle.brakes}, physics);
    }
    uint32_t held = control->flags;
    const int direction = held & 4 ? 0 : held & 0x80 ? 1 : held & 0x20 ? -1 : 0;
    bool reversing = direction * ship->rate[0] < 0;
    ShipTrackMotion *state = ship_motion_split(motion) && physics->track_motion
        ? &physics->track_motion[index] : NULL;
    if (state) {
        /* Retail doubles the entire reversal kick. Don't halve the
         * remaining shares when yaw crosses zero under a held button. */
        if (!checkpoint && direction && direction == state->countersteer) reversing = true;
        state->countersteer = reversing ? direction : 0;
        if (checkpoint) state->digital = direction;
        if (checkpoint || (held & 4) || direction != state->digital)
            state->stable = checkpoint && !(held & 4);
    }
    if (held & 4) {
        if (*in->steering_divisor == 0) *in->steering_divisor = 1;
        const int32_t input = sub(128, control->steer_axis);
        const int16_t target = (int16_t)((mul(mul(input, add(ship->yaw_rate_limit, 400)), 3) >> 1) /
                                        *in->steering_divisor);
        const int16_t rate = ship->rate[0];
        if (rate < target) {
            if (ship->steering_response >= target - rate) ship->rate[0] = target;
            else ship->rate[0] = (int16_t)add(rate, mul(ship->steering_response, rate >= 0 ? 1 : 2));
        } else if (target < rate) {
            if (target - rate >= -ship->steering_response) ship->rate[0] = target;
            ship->rate[0] = (int16_t)sub(ship->rate[0], mul(ship->steering_response, ship->rate[0] <= 0 ? 1 : 2));
        }
        if (motion.count > 1)
            ship->rate[0] = (int16_t)add(rate, ship_motion_delta(motion, sub(ship->rate[0], rate)));
    } else {
        const int32_t gain = mul(ship->steering_response, scale);
        const int32_t change = reversing ? sll(gain, sub(1, shift)) : sra(gain, shift);
        /* Integrate yaw with PAL's end rate only while the command holds.
         * Keep the live rate fractional so mid-tick edges respond immediately. */
        if (state && checkpoint)
            state->projected_rate = digital_rate(ship->rate[0], direction, change);
        ship->rate[0] = (int16_t)digital_rate(ship->rate[0], direction, ship_motion_delta(motion, change));
    }
    if (ship->rate[0] < -ship->yaw_rate_limit) ship->rate[0] = (int16_t)-ship->yaw_rate_limit;
    if (ship->yaw_rate_limit < ship->rate[0]) ship->rate[0] = ship->yaw_rate_limit;
    held = control->flags;
    if (held & 0x100) {
        const int32_t pitch = mul(sub(control->pitch_axis, 128), mul(scale, 36));
        ship->rate[1] = (int16_t)add(ship->rate[1], ship_motion_delta(motion, sra(pitch, add(shift, 7))));
    } else if (held & 0x50) {
        const int32_t pitch = ship_motion_delta(motion, sra(mul(scale, 36), shift));
        ship->rate[1] = (int16_t)add(ship->rate[1], held & 0x40 ? pitch : sub(0, pitch));
    }
    if (checkpoint && ship->timer == 75) {
        const int32_t eighth = ship->base_max_thrust >> 3;
        if (ship->thrust_scalar >= eighth * 5 && ship->thrust_scalar < eighth * 6) {
            ship->ship_class = 9;
            ship->thrust_scalar = ship->base_max_thrust;
            if (ship_racer_type_zero_mode_one(damage->racers, index)) {
                ship_sound_effect_play(damage->sound, damage->spatial, 14, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
                feedback(ship, damage, 0x20000, 0xe6);
            }
        }
    }
    if (checkpoint) {
        if (ship->ship_class > 0) --ship->ship_class;
        ship->timer = ship->timer > 0 ? sub(ship->timer, scale) : 0;
    }
    const int32_t thrust_before = ship->thrust_scalar;
    bool stalled = false;
    if (!(ship->flags_ec & 8)) {
        if ((checkpoint || in->substep_actions) && (control->flags & 0x200) && damage->energies[index] < 75 && !(ship->flags & 1)) {
            const int32_t factor = mul(ship->flags & 8 ? scale : sub(0, scale), 77);
            const Section *own = ship->section;
            for (unsigned a = 0; a < 3; ++a)
                *vel[a] = add(*vel[a], sra(mul(sub(own->next->pos[a], own->pos[a]), factor), add(shift, 7)));
            ship_damage(damage, 0x83, index, 0);
        }
        held = control->flags;
        const int16_t maximum = ship->base_max_thrust;
        if (held & 2) {
            const int16_t thrust = ship->thrust_scalar;
            const uint8_t input = control->throttle_axis;
            int32_t target = mul(maximum, input) / 200;
            const int32_t limit = mul(maximum, in->thrust_multiplier);
            if (limit < target) target = limit;
            if (motion.count > 1) {
                /* Split the slew limit, not the remaining error. Testing
                 * against 19 each phase stranded a released throttle at 17. */
                const int32_t ramp = ship_motion_delta(motion, 19);
                const int32_t gap = target - thrust;
                ship->thrust_scalar = thrust + (gap > ramp ? ramp : gap < -ramp ? -ramp : gap);
            } else if (input > 0) {
                if (target >= ship->thrust_scalar) {
                    const int32_t gap = sub(target, ship->thrust_scalar);
                    ship->thrust_scalar = (int16_t)add(ship->thrust_scalar, gap < 19 ? gap : 19);
                } else {
                    ship->thrust_scalar = (int16_t)sub(ship->thrust_scalar, 19);
                }
            } else if (ship->thrust_scalar >= 19) {
                ship->thrust_scalar = (int16_t)sub(ship->thrust_scalar, 19);
            }
        } else if (held & 0x4000) {
            const int32_t limit = mul(maximum, in->thrust_multiplier);
            ship->thrust_scalar = (int16_t)add(ship->thrust_scalar, ship_motion_delta(motion, step));
            if (limit < ship->thrust_scalar) ship->thrust_scalar = (int16_t)limit;
        } else {
            const int32_t decay = ship_motion_delta(motion, step >> 1);
            if (ship->thrust_scalar >= decay) {
                ship->thrust_scalar = (int16_t)sub(ship->thrust_scalar, decay);
                if (maximum < ship->thrust_scalar) ship->thrust_scalar = maximum;
            }
        }
    } else {
        ship->thrust_scalar = (int16_t)sub(ship->thrust_scalar,
            ship_motion_delta(motion, sll(mul(scale, 19), sub(1, shift))));
        if (ship->thrust_scalar < 0) {
            ship->thrust_scalar = 0;
            stalled = ship->speed < 300;
        }
        for (unsigned a = 0; a < 3; ++a) {
            *vel[a] = sub(*vel[a], ship_motion_damping(motion, *vel[a] >> 5, 1.0 / 32));
        }
    }
    if (scale == 0) {
        fprintf(stderr, "ship_player_control: speed_scale is zero; retail stops on a divide-by-zero trap at the speed feedback\n");
        abort();
    }
    const int32_t speed = ship->speed / scale;
    const int32_t level = in->control;
    if (level < -2 || level > 3) {
        fprintf(stderr, "ship_player_control: setup control %d reads undefined stack words outside the copied speed tables in retail\n", (int)level);
        abort();
    }
    /* Setup -2/-1 uses the packed entry rectangle as its divisor. Its
     * quotient has magnitude <= 1, below thresholds 209/250. */
    if (checkpoint && level >= 0) {
        static const int32_t divisors[4] = {125,167,209,250};
        static const int32_t thresholds[4] = {70,65,60,55};
        if (thresholds[level] < speed / divisors[level])
            feedback(ship, damage, 19200, 0xcc);
    }
    const ShipBrakePressure brakes = ship_airbrakes_step(ship, &control->flags,
        in->airbrakes ? in->airbrakes[index] : 0, motion);
    if (checkpoint || in->substep_actions) {
        ship_view_toggle(index, control, &in->view);
        /* Pickup 15 has a legacy held-fire path, still tested only at PAL cadence. */
        if (checkpoint || (control->pressed_flags & 0x2000))
            ship_pickup_trigger(ship, index, control, in->pickups);
        ship_pickup_discard(ship, index, control, in->pickups);
    }
    int32_t thrust = ship->thrust_scalar;
    if (motion.count > 1) {
        /* PAL ramps the throttle before applying force. Bias its kick without
         * moving the live throttle state ahead of the next input sample. */
        thrust = ship_motion_drift(motion, thrust_before, thrust);
        if (thrust < 0) thrust = 0;
        if ((held & 0x4000) && !(ship->flags_ec & 8)) {
            const int32_t limit = mul(ship->base_max_thrust, in->thrust_multiplier);
            if (thrust > limit) thrust = limit;
        }
    }
    if (state) state->project_yaw = state->stable;
    ship_physics_step(ship, (ShipDrive){thrust, brakes}, physics);
    if (state) state->project_yaw = false;
    if (stalled) {
        damage->wrecks[index] = 100;
        ship->flags_ec |= 4;
        damage->racers[index].f39c = damage->chase;
        ship->flags &= ~0x10004u;
    }
}
