/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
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

typedef struct { int32_t response, drag; } Resistance;

static Resistance resistance(const Ship *ship, ShipBrakePressure pressure, bool airborne)
{
    const int16_t brakes = (int16_t)add(pressure.left, pressure.right);
    return (Resistance){
        airborne ? add(sll(brakes, 2), 20) : ship->ground_response_divisor + (brakes >> 2),
        sra(mul(ship->base_drag_divisor, 0x4a - (brakes >> 3)), 7),
    };
}

static int32_t apply_drag(int32_t gained, int32_t drag, int32_t scale, int32_t shift)
{
    return sub(gained, sra(divide(mul(gained, scale), drag, "the drag"), shift));
}

static int32_t pal_velocity(int32_t velocity, int32_t target, int32_t force, int32_t mass,
                            Resistance r, int32_t scale, int32_t shift, bool airborne, int32_t *acc)
{
    const int32_t align = divide(sub(target, velocity), r.response, "the acceleration response");
    const int32_t total = add(align, divide(force, mass, "the mass"));
    *acc = airborne ? sra(mul(total, mul(scale, 77)), shift + 6) : sra(mul(total, 77), 6);
    const int32_t gained = add(velocity, airborne ? *acc : sra(mul(*acc, scale), shift));
    return apply_drag(gained, r.drag, scale, shift);
}

/* Pay for time on the pad, not a whole update for each partial crossing.
 * Entry goes through the normal PAL drive impulse. During the following
 * drift, apply alignment and drag only to the new push, not the ship again. */
static void section_push(Ship *ship, const ShipPhysics *in, ShipBrakePressure brakes,
                         const ShipTrackMotion *motion)
{
    const Section *own = ship->section;
    const int32_t gain = in->strong_pads ? (ship->flags & 0x20 ? 0x268 : 0x9a) : 0x4d;
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    const bool drift = motion && in->wall.now < motion->drive_until;
    Resistance r;
    if (drift) r = resistance(ship, brakes, false);
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    for (unsigned a = 0; a < 3; ++a) {
        const int32_t span = sub(own->next->pos[a], own->pos[a]);
        int32_t push = sra(mul(mul(span, gain), scale), shift + 6);
        if (drift) {
            int32_t unused;
            push = pal_velocity(push, 0, 0, ship->mass, r, scale, shift, false, &unused);
        }
        *vel[a] = add(*vel[a], motion ? ship_motion_delta(in->surface.step, push) : push);
    }
}

typedef enum { DRIVE_NORMAL, DRIVE_IMPULSE, DRIVE_DRIFT } DriveMode;

static void integrate_delta(Ship *ship, const int32_t delta[3], Resistance r, const ShipPhysics *in,
                            bool fixed_speed, DriveMode mode)
{
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    const ShipMotionStep step = in->surface.step;
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    int32_t *const pos[3] = {&ship->pos.vx, &ship->pos.vy, &ship->pos.vz};
    if (ship_motion_split(step) && mode == DRIVE_NORMAL) {
        const double normalized = ldexp(scale, -(shift & 31));
        const double align = normalized * (77.0 / 64) / r.response;
        const double friction = normalized / r.drag;
        /* For a fixed pre-impulse speed, alignment damps longitudinal
         * error just like sideways slip. */
        const double across = ship_motion_relaxation(step, align + friction - align * friction);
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
    for (unsigned a = 0; a < 3; ++a) {
        *vel[a] = add(*vel[a], mode == DRIVE_DRIFT ? ship_motion_delta(step, delta[a]) : delta[a]);
        *pos[a] = add(*pos[a], ship_motion_delta(step, ship_signed_shift(mul(*vel[a], scale), shift + 6)));
    }
}

/* A contact pays the full PAL kick once. During its drift, compare changed
 * controls with the original controls at the same pose and velocity. That
 * leaves later impacts intact and never reapplies the original drag. */
static void integrate(Ship *ship, const int32_t target[3], const int32_t force[3], ShipDrive drive,
                      const ShipPhysics *in, const ShipTrackMotion *motion, bool airborne, bool fixed_speed)
{
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    DriveMode mode = DRIVE_NORMAL;
    if (motion && in->wall.now < motion->drive_until) {
        mode = motion->drive_until - in->wall.now == SHIP_MOTION_UNITS &&
               in->wall.now >= motion->jump_until ? DRIVE_IMPULSE : DRIVE_DRIFT;
    }
    const bool drift = mode == DRIVE_DRIFT;
    const Resistance r = resistance(ship, drive.brakes, airborne);
    int32_t delta[3] = {0};
    if (!drift || drive.thrust != motion->drive.thrust ||
        drive.brakes.left + drive.brakes.right != motion->drive.brakes.left + motion->drive.brakes.right) {
        const Resistance prior = drift ? resistance(ship, motion->drive.brakes, airborne) : r;
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t end = pal_velocity(*vel[a], target[a], add(force[a], ship->thrust[a]),
                ship->mass, r, scale, shift, airborne, &ship->acc[a]);
            int32_t base = *vel[a];
            if (drift) {
                const int32_t change = sra(mul(sub(drive.thrust, motion->drive.thrust), ship->dir[a]), 6);
                int32_t unused;
                base = pal_velocity(base, target[a], add(force[a], sub(ship->thrust[a], change)),
                    ship->mass, prior, scale, shift, airborne, &unused);
            }
            delta[a] = sub(end, base);
        }
    }
    integrate_delta(ship, delta, r, in, fixed_speed, mode);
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
static void airbrake_yaw(const Ship *ship, int16_t *yaw, ShipBrakePressure pressure, const ShipPhysics *in)
{
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    const ShipMotionStep step = in->surface.step;
    const int16_t brakes = (int16_t)ship_signed_shift(sub(pressure.left, pressure.right), 3);
    *yaw = (int16_t)add(*yaw, ship_motion_delta(step,
        ship_signed_shift(mul(mul(brakes, ship->speed), scale), shift + 15)));
    int32_t steering = ship->rate[0];
    if (ship_motion_split(step)) {
        const ShipTrackMotion *state = in->track_motion ? &in->track_motion[ship->ship_index] : NULL;
        steering = state && state->project_yaw ? state->projected_rate
                                              : ship_motion_drift(step, in->steering_rate, steering);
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
    if (!ship_motion_split(step)) return (int16_t)sub(after_kick, loss);
    return (int16_t)add(rate, ship_motion_damping(step, sub(sub(after_kick, loss), rate), ldexp(scale, -(int)(shift & 31))));
}

/* Returns the contact distance the final test reads. */
static int32_t on_track(Ship *ship, const ShipPhysics *in, const int32_t target[3],
                        const TrackFace *face, ShipTrackMotion *motion, ShipDrive drive, bool fixed_speed)
{
    const Circuit *circuit = in->wall.circuit;
    const int32_t scale = in->surface.speed_scale, shift = in->surface.physics_shift;
    const ShipMotionStep step = in->surface.step;
    const VECTOR origin = face_origin(circuit, face);
    int32_t dist = ship_effect_plane_distance(in->wall.gte, origin, ship->pos, face->normal);
    if (dist < -300) dist = -300;
    int32_t clamped = dist;
    const int64_t now = in->wall.now;
    const bool on_pad = face->flags & 0x20;
    const bool boost = on_pad && (!motion || now >= motion->pad_until);
    const bool landing = dist <= 0 && (!motion || now >= motion->floor_until);
    if (on_pad) section_push(ship, in, drive.brakes, motion);
    /* Floor support and drive still fire only once per PAL interval. */
    if (landing || (dist > 0 && (boost || !motion ||
        (now >= motion->drive_until && now >= motion->pad_until)))) {
        ship_surface_contact(ship, face, dist, &in->surface);
    }
    if (motion && (boost || landing)) {
        if (boost) motion->pad_until = now + SHIP_MOTION_UNITS;
        if (landing) motion->floor_until = now + SHIP_MOTION_UNITS;
        if (now >= motion->drive_until) {
            motion->drive_until = now + SHIP_MOTION_UNITS;
            motion->drive = drive;
        }
    }
    if (dist < 75) dist = 75;
    const int32_t m = ship->hover_force_coefficient;
    const int32_t normal[3] = {face->normal.vx, face->normal.vy, face->normal.vz};
    int32_t force[3];
    for (unsigned a = 0; a < 3; ++a)
        force[a] = sub(mul(normal[a], sll(m, 8)) / dist, mul(normal[a], m));
    force[1] = add(force[1], 30000);
    const int32_t dy = sub(ship->section->pos[1], ship->pos.vy);
    track_lift(ship, in->wall.track, sub(dist, 400), scale, shift, step);
    force[1] = add(force[1], sll(dy, 6));

    const VECTOR start = ship->pos;
    integrate(ship, target, force, drive, in, motion, false, fixed_speed);

    const VECTOR probe = {add(ship->dir[0] >> 5, ship->pos.vx), add(ship->dir[1] >> 5, ship->pos.vy),
                          add(ship->dir[2] >> 5, ship->pos.vz), 0};
    dist = ship_effect_plane_distance(in->wall.gte, origin, probe, face->normal);
    if (ship->skip_ground_angles != 0) return dist;
    int32_t pitch_dist = dist;
    const bool impulse = motion && now < motion->drive_until && now >= motion->jump_until;
    const bool sample_pitch = !impulse || motion->drive_until - now == SHIP_MOTION_UNITS;
    if (impulse && sample_pitch) {
        /* Sample pitch from the same complete displacement as the impulse.
         * Otherwise the next pulse starts with a different thrust vector. */
        const VECTOR projected = {
            add(add(start.vx, ship->dir[0] >> 5), ship_signed_shift(mul(ship->vel.vx, scale), shift + 6)),
            add(add(start.vy, ship->dir[1] >> 5), ship_signed_shift(mul(ship->vel.vy, scale), shift + 6)),
            add(add(start.vz, ship->dir[2] >> 5), ship_signed_shift(mul(ship->vel.vz, scale), shift + 6)), 0};
        pitch_dist = ship_effect_plane_distance(in->wall.gte, origin, projected, face->normal);
    } else if (!impulse && ship_motion_split(step)) {
        /* The pitch controller measures a PAL tick's displacement, not a
         * substep's. Keep the actual probe distance for the wreck check. */
        const int32_t n = step.count - 1;
        const VECTOR projected = {add(probe.vx, mul(sub(ship->pos.vx, start.vx), n)),
                                  add(probe.vy, mul(sub(ship->pos.vy, start.vy), n)),
                                  add(probe.vz, mul(sub(ship->pos.vz, start.vz), n)), 0};
        pitch_dist = ship_effect_plane_distance(in->wall.gte, origin, projected, face->normal);
    }

    if (sample_pitch) {
        clamped = sub(clamped, pitch_dist);
        const int32_t pitch = pitch_dist < 600 ? sra(mul(add(clamped, 5), scale), shift) : sub(0, sra(mul(scale, 50), shift));
        ship->rate[1] = damped_turn(ship->rate[1], pitch, scale, shift + 2, impulse ? (ShipMotionStep){0} : step, sra);
    }
    airbrake_yaw(ship, &ship->angle[0], drive.brakes, in);
    if (in->surface.wrecks[ship->ship_index] != -1) return dist;
    const int32_t roll = shift != 0 ?
        ship_signed_shift(mul(mul(mul(ship->rate[0], scale), scale), scale), shift + 5 + shift + shift) :
        ship_signed_shift(sll(ship->rate[0], 1), 5);
    ship->rate[2] = damped_turn(ship->rate[2], roll, scale, shift + 1, step, sra);
    return dist;
}

static void off_track(Ship *ship, const ShipPhysics *in, const int32_t target[3],
                      const ShipTrackMotion *motion, ShipDrive drive)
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

    const int32_t lift_force[3] = {0, 80000, 0};
    integrate(ship, target, lift_force, drive, in, motion, true, false);
    if (!motion || in->wall.now >= motion->drive_until || in->wall.now < motion->jump_until)
        ship->rate[1] = damped_turn(ship->rate[1], sub(0, sra(mul(scale, 60), shift)), scale, shift + 2, step, sra);
    airbrake_yaw(ship, &ship->angle[0], drive.brakes, in);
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

/* PAL applies thrust and alignment before yaw. Using the latest nose for
 * every kick turns the path too early. Average the last 40 ms of headings
 * relative to the current one so crossing the angle wrap is continuous. */
static int32_t turn_direction(ShipTrackMotion *m, const Ship *ship, const ShipPhysics *in,
                              int32_t length, int32_t dir[3])
{
    const ShipMotionStep step = in->surface.step;
    const int n = step.count, yaw = ship->angle[0];
    if (m->next_turn != in->wall.now || m->count != step.count) {
        m->count = step.count;
        m->cursor = 0;
        m->alignment_length = length;
        for (int i = 0; i < n; ++i) m->headings[i] = yaw;
    }
    m->next_turn = in->wall.now + SHIP_MOTION_UNITS / n;
    m->headings[m->cursor] = yaw;
    if (++m->cursor == n) m->cursor = 0;
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += ((m->headings[i] - yaw + 2048) & 4095) - 2048;
    const int offset = (sum + (sum < 0 ? -n/2 : n/2)) / n;
    if (offset) {
        const int c = rcos(offset), s = rsin(offset);
        dir[0] = lrint((ship->dir[0] * c - ship->dir[2] * s) / 4096.0);
        dir[2] = lrint((ship->dir[2] * c + ship->dir[0] * s) / 4096.0);
    }
    /* Hold the speed sample, but never erase an intervening impulse. */
    if (!step.phase || m->last_vx != ship->vel.vx || m->last_vz != ship->vel.vz)
        m->alignment_length = length;
    return m->alignment_length;
}

void ship_physics_step(Ship *ship, ShipDrive drive, const ShipPhysics *in)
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
    drive.thrust = mul(drive.thrust, k);
    double *fraction = ship_motion_split(step) && in->pitch_fractions ? &in->pitch_fractions[ship->ship_index] : NULL;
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
    ShipTrackMotion *motion = ship_motion_split(step) && in->track_motion ? &in->track_motion[ship->ship_index] : NULL;
    ShipWallImpact *impact = ship_motion_split(step) && in->wall.impacts ? &in->wall.impacts[ship->ship_index] : NULL;
    if (impact) impact->touching = false;
    if (!(ship->flags & 0x10)) {
        ground = first_face(circuit, ship->section);
        if (ship_motion_split(step)) {
            ShipWallContact contact = in->wall;
            contact.response.substepped = true;
#ifndef SHIP_PSX
            ship_wall_collision_step(ship, ground->point, &contact, step.count);
#endif
            /* PAL samples speed before the impulse. Hold that alignment
             * target for its 40 ms response, without freezing the heading. */
            if (impact && impact->nose && contact.now - impact->time < SHIP_MOTION_UNITS) {
                if (impact->time == contact.now) impact->speed = length;
                length = impact->speed;
                fixed_speed = true;
            }
        } else {
            if (in->wall.impacts) in->wall.impacts[ship->ship_index].separation = (VECTOR){0};
            ship_wall_collision(ship, ground->point, &in->wall);
        }
        if (!(ship->flags & 0x20)) ++ground;
    } else if (impact) {
        impact->separation = (VECTOR){0};
    }
    if (impact && !impact->touching) impact->blocked = 0;
    const Section *own = ship->section;
    const bool jump_exit = !(ship->flags & 8) && !(own->flags & 2) && (own->prev->flags & 2) &&
        (!motion || in->wall.now >= motion->jump_until);
    int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
    if (motion && jump_exit) {
        motion->jump_until = motion->drive_until = in->wall.now + SHIP_MOTION_UNITS;
        motion->drive = drive;
        /* Establish launch velocity before any independent pad or landing. */
        for (unsigned a = 0; a < 3; ++a)
            *vel[a] = sll(mul(sub(own->next->pos[a], own->pos[a]), scale), shift + 2);
    }

    int32_t direction[3] = {ship->dir[0], ship->dir[1], ship->dir[2]};
    if (motion && ground && !fixed_speed && !ship->skip_ground_angles && !ship->autopilot_time_left &&
        !(ground->flags & 0x20) && in->wall.now >= motion->drive_until && (!impact || !impact->touching)) {
        length = turn_direction(motion, ship, in, length, direction);
        fixed_speed = true;
    }
    int32_t target[3];
    if (fraction && *fraction) {
        const int16_t pitch = ship->angle[1], next = (int16_t)(pitch + 1), yaw = ship->angle[0];
        const double dc = (rcos(next) - rcos(pitch)) * *fraction * (1.0 / 4096);
        const double direction_delta[3] = {-rsin(yaw) * dc, (rsin(pitch) - rsin(next)) * *fraction, rcos(yaw) * dc};
        for (unsigned a = 0; a < 3; ++a) {
            const double dir = direction[a] + direction_delta[a];
            ship->thrust[a] = (int32_t)floor(drive.thrust * dir * (1.0 / 64));
            target[a] = (int32_t)(length * dir * (1.0 / 4096));
        }
    } else {
        for (unsigned a = 0; a < 3; ++a) {
            ship->thrust[a] = sra(mul(drive.thrust, direction[a]), 6);
            target[a] = ship_signed_shift(mul(length, direction[a]), 12);
        }
    }

    int16_t *const angle = ship->angle;
    if (ground) dist = on_track(ship, in, target, ground, motion, drive, fixed_speed);
    else off_track(ship, in, target, motion, drive);

    /* Keep PAL's pitch-rate deadband, but don't round each resulting
     * angular displacement to a whole angle unit. */
    const int32_t pitch_pal = sra(mul(ship->rate[1] >> 4, scale), shift);
    const int32_t pitch = fraction ? 0 : ship_motion_delta(step, pitch_pal);
    double fractional_step = fraction ? (double)pitch_pal / step.count : 0;
    /* Distribute exact binary fractions: at 3x, 5x, 6x or 7x a tiny
     * remainder can select the adjacent heading for the next pad kick. */
    if (fraction && motion && in->wall.now < motion->drive_until && in->wall.now >= motion->jump_until)
        fractional_step = ship_motion_delta(step, mul(pitch_pal, 256)) / 256.0;
    if (fraction) add_pitch(&angle[1], fraction, fractional_step, true);
    else {
        angle[1] = (int16_t)add(angle[1], pitch);
        if (angle[1] < -700) angle[1] = -700;
    }
    angle[2] = damped_turn(angle[2], sra(mul(ship->rate[2], scale), shift), scale, shift + 3, step, sra);
    for (unsigned a = 0; a < 3; ++a) angle[a] = (int16_t)ship_angle_fold(angle[a]);

    if (jump_exit || (motion && in->wall.now < motion->jump_until)) {
        if (fraction) add_pitch(&angle[1], fraction, -fractional_step, false);
        else angle[1] = (int16_t)sub(angle[1], pitch);
    }
    if (jump_exit && !motion) {
        int32_t *const pos[3] = {&ship->pos.vx, &ship->pos.vy, &ship->pos.vz};
        for (unsigned a = 0; a < 3; ++a)
            *pos[a] = sub(*pos[a], ship_signed_shift(mul(*vel[a], scale), shift + 6));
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
    if (motion) {
        motion->last_vx = ship->vel.vx;
        motion->last_vz = ship->vel.vz;
    }
}
