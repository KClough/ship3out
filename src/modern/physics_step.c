/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_physics.h"
#include "collision_vectors.h"
#include "effects.h"
#include "racer_effects.h"
#include "ship_geometry.h"
#include "track_geometry.h"
#include <stdbool.h>
#include <stdio.h>
#include "ship_abort.h"

static int32_t mul(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }
static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t sub(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }
/* MIPS SRAV/SLLV: the count's low five bits. */
static int32_t sra(int32_t value, int32_t count) { return value >> (count & 31); }
static int32_t sll(int32_t value, int32_t count) { return (int32_t)((uint32_t)value << (count & 31)); }

/* Retail's checked division: break 7 for a zero divisor, break 6 for
 * INT32_MIN / -1. */
static int32_t divide(int32_t numerator, int32_t divisor, const char *what)
{
    if (divisor == 0 || (numerator == INT32_MIN && divisor == -1)) {
        fprintf(stderr, "ship_physics_step: %s divides %d by %d; retail stops on a %s trap there\n", what,
                (int)numerator, (int)divisor, divisor == 0 ? "divide-by-zero" : "division-overflow");
        abort();
    }
    return numerator / divisor;
}

static const TrackFace *first_face(const Circuit *circuit, const Section *section)
{
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1)) ++face;
    return face;
}

static VECTOR face_origin(const Circuit *circuit, const TrackFace *face)
{
    const TrackPoint *point = &circuit->points[face->point[0]];
    return (VECTOR){point->vx, point->vy, point->vz, 0};
}

void ship_physics_install_rescue(Ship *ship, Racer *racer, void (*rescue)())
{
    ship->handler = rescue;
    ship->flags |= 1;
    ship->timer = 500;
    ship->thrust_scalar = 0;
    racer->droid.height = 0x400;
    racer->droid.state = 2;
}

static void install_rescue(Ship *ship, const ShipPhysics *in)
{
    ship_physics_install_rescue(ship, &in->surface.racers[ship->ship_index], in->rescue);
}

/* Words: velocity += (next - own centre) * c * speed_scale >> (shift + 6). */
static void section_push(Ship *ship, int32_t c, int32_t scale, int32_t shift, ShipMotionStep step)
{
    const Section *own = ship->section;
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    for (unsigned a = 0; a < 3; ++a)
        *vel[a] = add(*vel[a], ship_motion_delta(step,
            sra(mul(mul(sub(own->next->pos[a], own->pos[a]), c), scale), shift + 6)));
}

/* Retail kicks velocity before drifting. A substep relaxes toward the same
 * PAL end velocity and drifts by its share of the interval. */
static void integrate(Ship *ship, const int32_t gained[3], int32_t drag, int32_t response,
                      const ShipPhysics *in, bool fixed_speed)
{
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    const ShipMotionStep step = in->surface.step;
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    int32_t *const pos[3] = {&ship->pos.vx, &ship->pos.vy, &ship->pos.vz};
    if (step.count > 1) {
        const double normalized = ldexp(scale, -(shift & 31));
        const double align = normalized * (77.0 / 64) / response;
        const double friction = drag ? normalized / drag : 0;
        /* When the wall response holds PAL's incoming speed as the target,
         * alignment damps longitudinal error just like sideways slip. */
        const double across = ship_motion_relaxation(step, align + friction - align * friction);
        int32_t delta[3];
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t end = sub(gained[a], sra(divide(mul(gained[a], scale), drag, "the drag"), shift));
            delta[a] = sub(end, *vel[a]);
        }
        double correction = 0;
        if (!fixed_speed) {
            const double along = ship_motion_relaxation(step, friction);
            double longitudinal = 0;
            for (unsigned a = 0; a < 3; ++a)
                longitudinal += (double)delta[a] * ship->dir[a];
            correction = longitudinal * (along - across) / (4096.0 * 4096);
        }
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t before = *vel[a];
            const double kick = delta[a] * across + ship->dir[a] * correction;
            *vel[a] = add(before, ship_motion_quantize(step, kick));
            const int32_t drift = ship_motion_drift(step, before, *vel[a]);
            *pos[a] = add(*pos[a], ship_motion_delta(step, ship_signed_shift(mul(drift, scale), shift + 6)));
        }
        return;
    }
    for (unsigned a = 0; a < 3; ++a)
        *vel[a] = sub(gained[a], sra(divide(mul(gained[a], scale), drag, "the drag"), shift));
    for (unsigned a = 0; a < 3; ++a)
        *pos[a] = add(*pos[a], ship_signed_shift(mul(*vel[a], scale), shift + 6));
}

static void lift(Ship *ship, int32_t a, int32_t scale, int32_t shift, ShipMotionStep step)
{
    ship->pos.vy = add(ship->pos.vy, ship_motion_delta(step, sra(mul(a, scale), shift)));
}

/* 800f04e8's per-track lift ramps; a is the clamped contact distance - 400. */
static void track_lift(Ship *ship, uint8_t track, int32_t a, int32_t scale, int32_t shift, ShipMotionStep step)
{
    const int32_t s = ship->lap_slot;
    switch (track) {
    case 0x10:
        if (s >= 0xc4 && s < 0xfc) {
            if (s < 0xcb) a = mul(a, s - 0xc3);
            else if (s >= 0xf5) a = mul(a, 0xfe - s);
            else {
                a = sll(a, 3);
                if (ship->angle[1] >= -499 && a > 1000)
                    ship->rate[1] = (int16_t)sub(ship->rate[1], ship_motion_delta(step, sra(mul(scale, 100), shift)));
            }
            lift(ship, a, scale, shift + 4, step);
        }
        if (s >= 0xff && s < 0x10c) {
            a /= 8;
            if (ship->angle[1] < 0)
                ship->rate[1] = (int16_t)add(ship->rate[1], ship_motion_delta(step, sra(mul(ship->speed, scale), shift + 7)));
            lift(ship, a, scale, shift + 4, step);
        }
        break;
    case 0x16:
        if (s >= 0x89 && s < 0xb4) {
            if (s < 0x92) a = mul(a, s - 0x88);
            else if (s >= 0xab) a = mul(a, 0xb4 - s);
            else {
                a = mul(a, 10);
                if (ship->angle[1] >= -299 && a > 1000)
                    ship->rate[1] = (int16_t)sub(ship->rate[1], ship_motion_delta(step, sra(mul(scale, 70), shift)));
            }
            lift(ship, a, scale, shift + 7, step);
        }
        break;
    case 0x15:
        if (s >= 0x39 && s < 0x50) {
            if (s < 0x40) a = mul(a, s - 0x38);
            else if (s >= 0x49) a = mul(a, 0x50 - s);
            else a = sll(a, 3);
            lift(ship, a, scale, shift + 5, step);
        }
        if (s >= 0xd1 && s < 0xec) {
            if (s < 0xd8) a = mul(a, s - 0xd0);
            else if (s >= 0xe5) a = mul(a, 0xec - s);
            else a = sll(a, 3);
            lift(ship, a, scale, shift + 5, step);
        }
        break;
    }
}

/* Yaw from the airbrakes and rate[0]. */
static void airbrake_yaw(const Ship *ship, int16_t *yaw, int32_t scale, int32_t shift, const ShipPhysics *in)
{
    const ShipMotionStep step = in->surface.step;
    const int16_t brakes = (int16_t)ship_signed_shift(sub(ship->left_airbrake, ship->right_airbrake), 3);
    *yaw = (int16_t)add(*yaw, ship_motion_delta(step,
        ship_signed_shift(mul(mul(brakes, ship->speed), scale), shift + 15)));
    int32_t steering = ship->rate[0];
    if (step.count > 1) {
        steering = ship_motion_drift(step, in->steering_rate, steering);
        if (steering > ship->yaw_rate_limit) steering = ship->yaw_rate_limit;
        if (steering < -ship->yaw_rate_limit) steering = -ship->yaw_rate_limit;
    }
    *yaw = (int16_t)add(*yaw, ship_motion_delta(step,
        ship_signed_shift(mul(steering, scale), shift + 6)));
}

/* LOSS_SHIFT is the PAL path's shift of rate * scale: sra, or the
 * toward-zero ship_signed_shift (8014b6a4) where retail calls it. */
static int16_t damped_turn(int16_t rate, int32_t kick, int32_t scale, unsigned shift, ShipMotionStep step,
                           int32_t (*loss_shift)(int32_t, int32_t))
{
    const int16_t after_kick = (int16_t)add(rate, kick);
    const int32_t loss = loss_shift(mul(after_kick, scale), (int32_t)shift);
    if (step.count <= 1) return (int16_t)sub(after_kick, loss);
    return (int16_t)add(rate, ship_motion_damping(step, sub(sub(after_kick, loss), rate), ldexp(scale, -(int)(shift & 31))));
}

/* Returns the contact distance the final test reads. */
static int32_t on_track(Ship *ship, const ShipPhysics *in, const int32_t target[3],
                        const TrackFace *face, bool fixed_speed)
{
    const Circuit *circuit = in->wall.circuit;
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    const ShipMotionStep step = in->surface.step;
    if ((face->flags & 0x20) && (ship->flags & 0x20)) section_push(ship, in->strong_pads ? 0x268 : 0x4d, scale, shift, step);
    if ((face[1].flags & 0x20) && !(ship->flags & 0x20)) section_push(ship, in->strong_pads ? 0x9a : 0x4d, scale, shift, step);
    if (!(ship->flags & 0x20)) ++face;

    const VECTOR origin = face_origin(circuit, face);
    int32_t dist = ship_effect_plane_distance(in->wall.gte, origin, ship->pos, face->normal);
    if (dist < -300) dist = -300;
    ship_surface_contact(ship, face, dist, &in->surface);
    int32_t clamped = dist;

    const int16_t brakes = (int16_t)add(ship->left_airbrake, ship->right_airbrake);
    const int32_t response = ship->ground_response_divisor + (brakes >> 2);
    const int32_t drag = sra(mul(ship->base_drag_divisor, 0x4a - (brakes >> 3)), 7);
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    for (unsigned a = 0; a < 3; ++a)
        ship->acc[a] = divide(sub(target[a], *vel[a]), response, "the acceleration response");
    if (dist < 75) dist = 75;
    const int32_t m = ship->hover_force_coefficient;
    const int32_t normal[3] = {face->normal.vx, face->normal.vy, face->normal.vz};
    int32_t force[3];
    for (unsigned a = 0; a < 3; ++a)
        force[a] = sub(mul(normal[a], sll(m, 8)) / dist, mul(normal[a], m));
    force[1] = add(force[1], 30000);
    const int32_t dy = sub(ship->section->pos[1], ship->pos.vy);
    const int32_t mass = ship->mass;
    track_lift(ship, in->wall.track, sub(dist, 400), scale, shift, step);
    force[1] = add(force[1], sll(dy, 6));

    int32_t gained[3];
    for (unsigned a = 0; a < 3; ++a) {
        const int32_t acc = add(ship->acc[a], divide(add(force[a], ship->thrust[a]), mass, "the mass"));
        ship->acc[a] = sra(mul(acc, 77), 6);
        const int32_t kick = sra(mul(ship->acc[a], scale), shift);
        gained[a] = add(*vel[a], kick);
    }
    VECTOR start;
    if (step.count > 1) start = ship->pos;
    integrate(ship, gained, drag, response, in, fixed_speed);

    const VECTOR probe = {add(ship->dir[0] >> 5, ship->pos.vx), add(ship->dir[1] >> 5, ship->pos.vy),
                          add(ship->dir[2] >> 5, ship->pos.vz), 0};
    dist = ship_effect_plane_distance(in->wall.gte, origin, probe, face->normal);
    if (ship->skip_ground_angles != 0) return dist;
    int32_t pitch_dist = dist;
    if (step.count > 1) {
        /* The pitch controller measures a PAL tick's displacement, not a
         * substep's. Keep the actual probe distance for the wreck check. */
        const int32_t n = step.count - 1;
        const VECTOR projected = {add(probe.vx, mul(sub(ship->pos.vx, start.vx), n)),
                                  add(probe.vy, mul(sub(ship->pos.vy, start.vy), n)),
                                  add(probe.vz, mul(sub(ship->pos.vz, start.vz), n)), 0};
        pitch_dist = ship_effect_plane_distance(in->wall.gte, origin, projected, face->normal);
    }

    clamped = sub(clamped, pitch_dist);
    const int32_t pitch = pitch_dist < 600 ? sra(mul(add(clamped, 5), scale), shift) : sub(0, sra(mul(scale, 50), shift));
    ship->rate[1] = damped_turn(ship->rate[1], pitch, scale, shift + 2, step, sra);
    airbrake_yaw(ship, &ship->angle[0], scale, shift, in);
    if (in->surface.wrecks[ship->ship_index] != -1) return dist;
    const int32_t roll = shift != 0 ?
        ship_signed_shift(mul(mul(mul(ship->rate[0], scale), scale), scale), shift + 5 + shift + shift) :
        ship_signed_shift(sll(ship->rate[0], 1), 5);
    ship->rate[2] = damped_turn(ship->rate[2], roll, scale, shift + 1, step, sra);
    return dist;
}

static void off_track(Ship *ship, const ShipPhysics *in, const int32_t target[3])
{
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    const ShipMotionStep step = in->surface.step;
    Gte *gte = in->wall.gte;
    VECTOR out;
    ship_section_projection(&out, ship->pos, ship->section->next->pos, ship->section->pos, gte);
    VECTOR fall = {sub(out.vx, ship->pos.vx), sub(out.vy, ship->pos.vy), sub(out.vz, ship->pos.vz), 0};
    if (fall.vy > 0) {
        fall.vy >>= 7;
    } else {
        fall.vx = sll(fall.vx, 3);
        fall.vy = sll(fall.vy, 3);
        fall.vz = sll(fall.vz, 3);
    }
    if (ship_vector_magnitude(fall, gte) > 32000) install_rescue(ship, in);

    const int16_t brakes = (int16_t)add(ship->left_airbrake, ship->right_airbrake);
    const int32_t response = add(sll(brakes, 2), 20);
    const int32_t mass = ship->mass;
    const int32_t drag = sra(mul(ship->base_drag_divisor, 0x4a - (brakes >> 3)), 7);
    const int32_t lift_force[3] = {0, 80000, 0};
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    for (unsigned a = 0; a < 3; ++a)
        ship->acc[a] = divide(sub(target[a], *vel[a]), response, "the airborne response");
    int32_t gained[3];
    for (unsigned a = 0; a < 3; ++a) {
        const int32_t acc = add(ship->acc[a], divide(add(ship->thrust[a], lift_force[a]), mass, "the mass"));
        ship->acc[a] = sra(mul(acc, mul(scale, 77)), shift + 6);
        gained[a] = add(*vel[a], ship->acc[a]);
    }
    integrate(ship, gained, drag, response, in, false);

    ship->rate[1] = damped_turn(ship->rate[1], sub(0, sra(mul(scale, 60), shift)), scale, shift + 2, step, sra);
    airbrake_yaw(ship, &ship->angle[0], scale, shift, in);
    /* Airborne, retail damps the roll rate toward zero, not with sra. */
    ship->rate[2] = damped_turn(ship->rate[2], ship_signed_shift(mul(ship->rate[0], scale), shift + 5),
                                scale, shift + 1, step, ship_signed_shift);
}

static void add_pitch(int16_t *angle, double *fraction, double delta, bool clamp)
{
    double value = *angle + *fraction + delta;
    if (clamp && value < -700) value = -700;
    const double whole = floor(value);
    *angle = (int16_t)whole;
    *fraction = value - whole;
}

void ship_physics_step(Ship *ship, int32_t thrust, const ShipPhysics *in)
{
    if (ship->ship_index > 14) {
        fprintf(stderr, "ship_physics_step: ship_index %u is past the 15 racers; retail reads other game "
                        "memory as its racer\n", (unsigned)ship->ship_index);
        abort();
    }
    if (ship->ship_class < 0) {
        fprintf(stderr, "ship_physics_step: boost countdown %d is negative; retail then scales thrust by a "
                        "leftover register of its caller\n", (int)ship->ship_class);
        abort();
    }
    const Circuit *circuit = in->wall.circuit;
    Gte *gte = in->wall.gte;
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    const ShipMotionStep step = in->surface.step;
    const int32_t k = ship->ship_class == 0 ? 1 : ship->ship_class <= 2 ? 3 : 6;
    double *fraction = step.count > 1 && in->pitch_fractions ? &in->pitch_fractions[ship->ship_index] : NULL;
    const VECTOR quarter = {ship->vel.vx >> 2, ship->vel.vy >> 2, ship->vel.vz >> 2, 0};
    int32_t length = sll(ship_vector_magnitude(quarter, gte), 2);
    if (ship->autopilot_time_left == 0) ship->speed = (uint16_t)(length >> 1);

    /* 80119d50, the only caller, leaves 0x80170000 in the register retail
     * keeps the distance in; nothing below writes it off the track unless
     * the section is a jump. */
    int32_t dist = (int32_t)0x80170000u;
    const TrackFace *ground = NULL;
    if (ship->section->flags & 2) {
        const TrackFace *face = first_face(circuit, ship->section);
        dist = ship_effect_plane_distance(gte, face_origin(circuit, face), ship->pos, face->normal);
        if (ship_face_contains(circuit, face, ship->pos, dist, 2, gte) == 0) ship->flags |= 0x10;
    }
    bool fixed_speed = false;
    ShipWallImpact *impact = step.count > 1 && in->wall.impacts ? &in->wall.impacts[ship->ship_index] : NULL;
    if (impact) impact->touching = false;
    if (!(ship->flags & 0x10)) {
        ground = first_face(circuit, ship->section);
        if (step.count > 1) {
            ShipWallContact contact = in->wall;
            contact.response.substepped = true;
            ship_wall_collision(ship, ground->point, &contact);
            /* PAL samples speed before the impulse. Hold that alignment
             * target for its 40 ms response, without freezing the heading. */
            if (impact && impact->nose && contact.now - impact->time < SHIP_MOTION_UNITS) {
                if (impact->time == contact.now) impact->speed = length;
                length = impact->speed;
                fixed_speed = true;
            }
        } else ship_wall_collision(ship, ground->point, &in->wall);
    }
    if (impact && !impact->touching) impact->blocked = 0;

    int32_t target[3];
    if (fraction && *fraction) {
        const int16_t pitch = ship->angle[1], next = (int16_t)(pitch + 1), yaw = ship->angle[0];
        const double dc = (rcos(next) - rcos(pitch)) * *fraction * (1.0 / 4096);
        const double direction_delta[3] = {-rsin(yaw) * dc, (rsin(pitch) - rsin(next)) * *fraction, rcos(yaw) * dc};
        for (unsigned a = 0; a < 3; ++a) {
            const double dir = ship->dir[a] + direction_delta[a];
            ship->thrust[a] = (int32_t)floor(thrust * k * dir * (1.0 / 64));
            target[a] = (int32_t)(length * dir * (1.0 / 4096));
        }
    } else {
        for (unsigned a = 0; a < 3; ++a) {
            ship->thrust[a] = sra(mul(thrust, mul(ship->dir[a], k)), 6);
            target[a] = ship_signed_shift(mul(length, ship->dir[a]), 12);
        }
    }

    int16_t *const angle = ship->angle;
    if (ground) dist = on_track(ship, in, target, ground, fixed_speed);
    else off_track(ship, in, target);

    /* Keep PAL's pitch-rate deadband, but don't round each resulting
     * angular displacement to a whole angle unit. */
    const int32_t pitch_pal = sra(mul(ship->rate[1] >> 4, scale), shift);
    const int32_t pitch = fraction ? 0 : ship_motion_delta(step, pitch_pal);
    const double fractional_step = fraction ? (double)pitch_pal / step.count : 0;
    if (fraction) add_pitch(&angle[1], fraction, fractional_step, true);
    else {
        angle[1] = (int16_t)add(angle[1], pitch);
        if (angle[1] < -700) angle[1] = -700;
    }
    angle[2] = damped_turn(angle[2], sra(mul(ship->rate[2], scale), shift), scale, shift + 3, step, sra);
    for (unsigned a = 0; a < 3; ++a) angle[a] = (int16_t)ship_angle_fold(angle[a]);

    const Section *own = ship->section;
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    int32_t *const pos[3] = {&ship->pos.vx, &ship->pos.vy, &ship->pos.vz};
    const bool jump_exit = !(ship->flags & 8) && !(own->flags & 2) && (own->prev->flags & 2) &&
        (step.phase == 0 || own != ship->last_section);
    if (jump_exit) {
        if (fraction) add_pitch(&angle[1], fraction, -fractional_step, false);
        else angle[1] = (int16_t)sub(angle[1], pitch);
        for (unsigned a = 0; a < 3; ++a)
            *pos[a] = sub(*pos[a], ship_motion_delta(step, ship_signed_shift(mul(*vel[a], scale), shift + 6)));
        for (unsigned a = 0; a < 3; ++a)
            *vel[a] = sll(mul(sub(own->next->pos[a], own->pos[a]), scale), shift + 2);
        for (unsigned a = 0; a < 3; ++a)
            *pos[a] = add(*pos[a], ship_motion_delta(step, ship_signed_shift(mul(*vel[a], scale), shift + 6)));
    }

    int32_t heading = 0;
    for (unsigned a = 0; a < 3; ++a) heading = add(heading, mul(sub(own->next->pos[a], own->pos[a]), ship->dir[a]));
    if (heading < 0 && ship->pos.vy >= add(own->pos[1], 1000) && (ship->flags & 0x10) && (own->flags & 2) &&
        !(own->prev->flags & 2))
        install_rescue(ship, in);

    const bool human = ship_racer_type_zero(in->surface.racers, ship->ship_index);
    const bool wrecked = human && in->surface.wrecks[ship->ship_index] > 32;
    if (wrecked) {
        ship->hover_force_coefficient = 0;
        if (dist < 30) {
            ship->active = 1;
        } else {
            int32_t *const actual_vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
            for (unsigned a = 0; a < 3; ++a) *actual_vel[a] = sub(*actual_vel[a], *actual_vel[a] >> 4);
            for (unsigned a = 0; a < 3; ++a) ship->acc[a] = sub(ship->acc[a], ship->acc[a] >> 4);
            ship->active = 0;
            ship->thrust_scalar = 0;
            ship->rate[0] = (int16_t)(ship->rate[0] - (ship->rate[0] >> 5));
            ship->rate[1] = (int16_t)(ship->rate[1] - (ship->rate[1] >> 6));
            ship->rate[2] = (int16_t)(ship->rate[2] - (ship->rate[2] >> 1));
            ship->rate[2] = (int16_t)(ship->rate[2] < 0 ? ship->rate[2] - 32 : ship->rate[2] + 32);
        }
    }
}
