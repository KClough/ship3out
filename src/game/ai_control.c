/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "ai_control.h"
#include "racer_effects.h"
#include "collision_vectors.h"
#include "ship_physics.h"
#include "sound_effects.h"
#include "gte_math.h"
#include <libgte.h>
#include <stdbool.h>
#include <stdio.h>
#ifdef SHIP_PSX
#include <string.h>
#endif
#include "ship_abort.h"

static int32_t mul(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }
static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t sub(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }
static int32_t sra(int32_t a, int32_t shift) { return a >> (shift & 31); }

static Ship *checked_ship(Ship *ships, int32_t index)
{
    if ((uint32_t)index >= 15) {
        fprintf(stderr, "ship_ai_control: ship/racer index %d is outside the fifteen owners\n", (int)index);
        abort();
    }
    return &ships[index];
}

static int32_t divide(int32_t value, int32_t divisor)
{
    if (!divisor || (value == INT32_MIN && divisor == -1)) {
        fprintf(stderr, "ship_ai_control: %d / %d takes retail's division trap\n", (int)value, (int)divisor);
        abort();
    }
    return value / divisor;
}

/* kick collects the PAL velocity kicks for drift() when substepping; the
 * PAL path adds them to the velocity in place, as retail does. */
static void steer(Ship *ship, const ShipAiMotion *motion, const ShipAiControl *in, ShipMotionStep step,
                  int32_t kick[3])
{
    const int32_t scale = in->speed_scale, shift = in->physics_shift, gain = mul(scale, 77);
    const int32_t *const dir = motion->dir;
    int32_t *velocity[3] = {&ship->vel.vx,&ship->vel.vy,&ship->vel.vz};
    if (ship_motion_split(step))
        for (unsigned a = 0; a < 3; ++a) velocity[a] = &kick[a];
    VECTOR projection = {0};
    ship_section_projection(&projection, ship->pos, motion->toward, motion->at, in->gte);
    if (!motion->grounded) {
        ship->acc[0] = add(dir[0],sub(projection.vx,ship->pos.vx) >> 1);
        ship->acc[1] = dir[1];
        ship->acc[2] = add(dir[2],sub(projection.vz,ship->pos.vz) >> 1);
        for (unsigned a = 0; a < 3; ++a)
            *velocity[a] = add(*velocity[a],sra(mul(ship->acc[a],gain),add(shift,6)));
        int16_t pitch = -200 - ship->angle[1];
        ship->angle[1] += ship_motion_turn(step, pitch >> 4, pitch / 16.0, 1.0 / 16);
        int16_t yaw = -ratan2(dir[0],dir[2]) - ship->angle[0];
        if (yaw > 2048) yaw -= 4096;
        else if (yaw < -2048) yaw += 4096;
        ship->angle[0] += ship_motion_turn(step, yaw >> 4, yaw / 16.0, 1.0 / 16);
        if (!step.phase) { ship->rate[0] = yaw; ship->rate[1] = pitch; }
        return;
    }
    const int32_t p[3] = {projection.vx,projection.vy,projection.vz};
    const int32_t pos[3] = {ship->pos.vx,ship->pos.vy,ship->pos.vz};
    for (unsigned a = 0; a < 3; ++a) {
        ship->acc[a] = add(dir[a],sub(p[a],pos[a]));
        *velocity[a] = add(*velocity[a],sra(mul(ship->acc[a],gain),add(shift,6)));
    }
    const TrackFace *face = motion->face;
    const TrackPoint *point = &in->avoidance->circuit->points[face->point[0]];
    const VECTOR origin = {point->vx,point->vy,point->vz,0};
    int32_t distance_to_face = ship_effect_plane_distance(in->gte, origin, ship->pos, face->normal);
    if (distance_to_face < 50) distance_to_face = 50;
    const int32_t force = (int32_t)((uint32_t)(int32_t)ship->hover_force_coefficient << 8);
    const int32_t normal[3] = {face->normal.vx,face->normal.vy,face->normal.vz};
    for (unsigned a = 0; a < 3; ++a) {
        ship->acc[a] = sub(divide(mul(normal[a],force),distance_to_face),(int32_t)((uint32_t)normal[a] << 6)) >> 8;
        *velocity[a] = add(*velocity[a],sra(mul(ship->acc[a],scale),shift));
    }
    const int32_t horizontal = (int32_t)ship_square_root0(in->gte, add(mul(dir[0],dir[0]),mul(dir[2],dir[2])));
    /* rate[0..1] are the PAL update's decision inputs (speed loss, the
     * autopilot handover): the rates at its start, not a substep's. */
    int16_t yaw = -ratan2(dir[0],dir[2]) - ship->angle[0];
    yaw += ship->yaw_bias;
    /* All shares of this turn see the disturbance before its PAL decay. */
    if (step.phase + 1 >= step.count) ship->yaw_bias -= ship->yaw_bias >> 3;
    if (yaw > 2048) yaw -= 4096;
    else if (yaw < -2048) yaw += 4096;
    yaw = sra(mul(yaw,gain),add(shift,6));
    const double fraction = ship_motion_split(step) ? ldexp(gain, -(int)(((uint32_t)shift + 6) & 31)) : 0;
    ship->angle[0] += ship_motion_turn(step, yaw >> 3, yaw / 8.0, fraction / 8);
    int16_t pitch = -ratan2(dir[1],horizontal) - ship->angle[1];
    pitch = sra(mul(pitch,gain),add(shift,6));
    ship->angle[1] += ship_motion_turn(step, pitch >> 4, pitch / 16.0, fraction / 16);
    if (!step.phase) { ship->rate[0] = yaw; ship->rate[1] = pitch; }
    if (!ship_motion_split(step)) {
        ship->rate[2] += ship_signed_shift(yaw,2);
        ship->rate[2] -= ship->rate[2] >> 1;
        ship->angle[2] += ship->rate[2];
        ship->angle[2] -= ship->angle[2] >> 3;
    } else {
        /* PAL halves the roll rate's distance to rate[0]/4, then keeps
         * 7/8 of the bank plus that rate: the bank settles at 7 x rate. */
        const double target = ship_signed_shift(yaw,2);
        ship->rate[2] += ship_motion_quantize(step, (target - ship->rate[2]) / 2 * ship_motion_relaxation(step, 0.5));
        ship->angle[2] += ship_motion_quantize(step,
            (7.0 * ship->rate[2] - ship->angle[2]) / 8 * ship_motion_relaxation(step, 1.0 / 8));
    }
}

static void drift(Ship *ship, int32_t scale, ShipMotionStep step, const int32_t kick[3])
{
    int32_t *const velocity[3] = {&ship->vel.vx,&ship->vel.vy,&ship->vel.vz};
    int32_t *const position[3] = {&ship->pos.vx,&ship->pos.vy,&ship->pos.vz};
    const double loss = scale / 16.0, relaxation = ship_motion_relaxation(step, loss);
    for (unsigned a = 0; a < 3; ++a) {
        const int32_t before = *velocity[a];
        if (!ship_motion_split(step))
            *velocity[a] = sub(before,mul(before,scale) >> 4);
        else /* PAL keeps 1 - loss of velocity + kick: relax toward that
              * equilibrium, so the terminal speed doesn't depend on the rate. */
            *velocity[a] = add(before, ship_motion_quantize(step,
                (((double)before + kick[a]) * (1 - loss) - before) * relaxation));
        /* PAL drifts with the damped velocity: recover that displacement
         * while the velocity is still changing. */
        const int32_t moved = ship_motion_drift(step, before, *velocity[a]);
        *position[a] = add(*position[a],ship_motion_delta(step, mul(moved,scale) >> 7));
    }
    for (unsigned a = 0; a < 3; ++a) ship->angle[a] = ship_angle_fold(ship->angle[a]);
}

static void decide(Ship *ships, int32_t index, const ShipAiControl *in, ShipAiMotion *motion);

/* Autopilot alone has a second floor response. A near miss adds velocity;
 * a penetration moves the hull directly. Pay that displacement over 40 ms
 * even when the first share already takes the hull clear of the plane. */
static void autopilot_floor(Ship *ship, ShipAiMotion *motion, const ShipAiControl *in)
{
    const ShipMotionStep step = in->step;
    if (!motion->grounded || ship->autopilot_time_left <= 0) {
        motion->lift_left = 0;
        return;
    }
    if (!ship_motion_split(step) || !motion->lift_left) {
        const TrackFace *face = motion->face;
        const TrackPoint *p = &in->avoidance->circuit->points[face->point[0]];
        const VECTOR origin = {p->vx,p->vy,p->vz,0};
        const int32_t d = ship_effect_plane_distance(in->gte, origin, ship->pos, face->normal);
        if (d >= 31) return;
        const VECTOR before = d <= 0 ? ship->pos : ship->vel;
        ship_surface_push(ship, face, d, in->speed_scale, in->physics_shift);
        if (!ship_motion_split(step)) return;
        if (d > 0) {
            ship->vel.vx = add(before.vx, ship_motion_delta(step, sub(ship->vel.vx, before.vx)));
            ship->vel.vy = add(before.vy, ship_motion_delta(step, sub(ship->vel.vy, before.vy)));
            ship->vel.vz = add(before.vz, ship_motion_delta(step, sub(ship->vel.vz, before.vz)));
            return;
        }
        motion->lift[0] = sub(ship->pos.vx, before.vx);
        motion->lift[1] = sub(ship->pos.vy, before.vy);
        motion->lift[2] = sub(ship->pos.vz, before.vz);
        ship->pos = before;
        motion->lift_left = SHIP_MOTION_UNITS;
    }
    const unsigned span = SHIP_MOTION_UNITS / step.count;
    const unsigned left = motion->lift_left > span ? motion->lift_left - span : 0;
    int32_t *pos[] = {&ship->pos.vx, &ship->pos.vy, &ship->pos.vz};
    for (unsigned a = 0; a < 3; ++a) {
        const int64_t lift = motion->lift[a];
        *pos[a] = add(*pos[a], lift * motion->lift_left / SHIP_MOTION_UNITS - lift * left / SHIP_MOTION_UNITS);
    }
    motion->lift_left = left;
}

bool ship_ai_motion_substep(Ship *ships, int32_t index, const ShipAiControl *in)
{
    Ship *ship = checked_ship(ships, index);
    ShipAiMotion *motion = &in->motion[index];
    if (!motion->active || (ship->handler != ship_ai_control && ship->handler != in->player))
        return motion->active = false;
    int32_t kick[3] = {0};
    /* A weapon hit earlier in this update may have cut the speed (>> 5 per
     * rocket) below what the rest of a falling pace takes away: stop at 0
     * instead of wrapping the u16 to ~65535, which launched the ship. */
    const int32_t speed = ship->speed + ship_motion_delta(in->step, motion->pace);
    ship->speed = (uint16_t)(speed < 0 ? 0 : speed);
    if (ship->handler == ship_ai_control) decide(ships, index, in, motion);
    steer(ship, motion, in, in->step, kick);
    autopilot_floor(ship, motion, in);
    drift(ship, in->speed_scale, in->step, kick);
    if (motion->handover && in->step.phase + 1 == in->step.count) ship->rate[2] *= 2;
    return true;
}

/* The decisions of one step. The speed's (gain or boost, turn, pitch and
 * slow-section losses, pads) are the PAL update's whole, at phase 0: a
 * threshold controller whose per-step split ran the field 0.3-0.4% fast;
 * the caller spreads their sum over the steps. The rest (lead, avoidance,
 * wander, weapon fire, route choice, the steering line) test every step's
 * state. The losses read motion->rate. */
static void decide(Ship *ships, int32_t index, const ShipAiControl *in, ShipAiMotion *motion)
{
    static const int16_t pads[4] = {150,250,300,350};
    static const int16_t ceilings[4] = {4600,6000,7400,7500};
    static const int16_t increments[4] = {145,218,290,364};
    if (in->speed >= 4) {
        fprintf(stderr, "ship_ai_control: speed class %u reads outside retail's copied stack table\n", (unsigned)in->speed);
        abort();
    }
    int32_t pad = pads[in->speed], ceiling = ceilings[in->speed];
    if (in->triple_speed) { ceiling *= 8; pad *= 6; }
    if (in->strong_pads) pad *= 2;
    const Racer *racers = in->avoidance->racers;
    const Circuit *circuit = in->avoidance->circuit;
    const ShipWeapons *weapons = in->pickups->weapons;
    const int32_t scale = in->speed_scale, shift = in->physics_shift;
    const bool pace = !in->step.phase;
    int32_t lead = 99;
    for (unsigned i = 0; i < in->entrant_count; ++i) {
        const int32_t entrant = in->entrants[i];
        if (entrant >= 15) checked_ship(ships, entrant);
        if (!ship_racer_type_zero(racers, entrant)) continue;
        if (racers[entrant].place < lead) /* Retail compares place with the previous INDEX. */
            lead = entrant;
    }
    Ship *ship = checked_ship(ships, index);
    if (pace) {
        unsigned gain; /* retail's speed path */
        if (ship->boost > 0) {
            ship->timer = 0;
            ship->boost = sub(ship->boost, scale);
            gain = ship->speed <= ceiling;
            if (gain) ship->speed += increments[in->speed];
        } else if (ship->autopilot_time_left == 0) {
            checked_ship(ships, lead);
            const uint8_t q = (uint8_t)(12 - racers[lead].place);
            gain = 2 + (ship->speed_cap + q * in->speed_class->cap[in->speed] >= ship->speed);
            if (gain == 3)
                ship->speed += ship->speed_add + ((q * in->speed_class->grip[in->speed]) >> 4);
        } else {
            gain = 4 + (ship->speed_cap >= ship->speed);
            if (gain == 5) ship->speed += ship->speed_add;
        }
    }

    VECTOR direction = {0};
    const bool grounded = motion->grounded = !(ship->flags & 0x10);
    if (grounded) {
        const TrackFace *face = &circuit->faces[ship->section->face];
        while (!(face->flags & 1)) ++face;
        checked_ship(ships, lead);
        const int16_t my = in->laps[ship->lap_slot].pos;
        int16_t distance = my - in->laps[ships[lead].lap_slot].pos;
        /* 1 lead behind, 2 neighbour, 4 neighbour behind, 8 near, 16 steer. */
        unsigned path = distance < 0;
        if (distance < 0) distance += in->section_count;
        const int16_t neighbor = (int16_t)ship_neighbor(ships, in->order, in->order_count, (int16_t)index, 0x8000);
        int32_t offset[3] = {0};
        if (neighbor != -1) {
            checked_ship(ships, neighbor);
            int16_t gap = in->laps[ships[neighbor].lap_slot].pos - my;
            path |= 2 | (gap < 0) << 2;
            if (gap < 0) gap += in->section_count;
            path |= (gap < 32) << 3;
            if (gap < 32 && ships[neighbor].update_displacement < ship->update_displacement)
                path |= 16;
        }
        if (path & 16)
            ship_avoidance_steer(offset, in->avoidance, ships, (int16_t)index, neighbor);
        else
            ship_wander_edge(offset, in->avoidance, face, index);
#ifdef SHIP_PSX
        /* The range bands only gate weapon fire. */
        if (ship->autopilot_time_left == 0 && ship->pickup) {
#else
        if (ship->autopilot_time_left == 0) {
#endif
            const bool wrapped = distance > in->section_count / 2;
            if (wrapped) distance -= in->section_count;
            int16_t rank = 100;
            if (distance >= -79 && distance <= 83) {
                if (distance >= 41 && distance <= 80) rank = 3;
                if (distance >= 21 && distance <= 40) rank = 2;
                if (distance >= 13 && distance <= 20) rank = 1;
                if (distance >= -8 && distance <= 12) rank = 0;
                if (distance >= -20 && distance <= -9) rank = -1;
                if (distance >= -40 && distance <= -21) rank = -2;
                if (distance >= -80 && distance <= -41) rank = -3;
            }
            const uint8_t pickup = ship->pickup;
            const unsigned gate = ship->flags & 0x4000 ? 0 : ship->flags_ec & 0x20000 ? 1 : !pickup ? 2
                : rank == 100 ? 3 : ships[lead].flags_ec & 0x18000 ? 4 : 5;
            if (gate == 5) {
                if (ship->flags_ec & 0x20) {
                    if (rank == -3 && (pickup == 13 || pickup == 7)) {
                        ship_sound_effect_play(weapons->sound, weapons->spatial, 27, 255, 15, 15, 256, (ShipSoundPhase){0,0});
                        ship->target[0] = -1; ship->target[1] = -1;
                        ship_pickup_fire(ship, index, ship->pickup, in->pickups);
                    } else if (rank == 1 && pickup == 6) {
                        ship_pickup_fire(ship, index, ship->pickup, in->pickups);
                        ship_sound_effect_play(weapons->sound, weapons->spatial, 27, 255, 15, 15, 256, (ShipSoundPhase){0,0});
                    }
                } else if (ship->flags_ec & 0x40) {
                    if ((rank == -3 || rank == -2) && (pickup == 13 || pickup == 7)) {
                        ship->target[0] = lead; ship->target[1] = lead;
                        ship_pickup_fire(ship, index, ship->pickup, in->pickups);
                        ship_sound_effect_play(weapons->sound, weapons->spatial, 27, 255, 15, 15, 256, (ShipSoundPhase){0,0});
                    }
                    if (rank == 1 && pickup == 6) {
                        ship_pickup_fire(ship, index, ship->pickup, in->pickups);
                        ship_sound_effect_play(weapons->sound, weapons->spatial, 27, 255, 15, 15, 256, (ShipSoundPhase){0,0});
                    }
                }
                if ((pickup == 5 || pickup == 11) && rank >= 1 && rank <= 3)
                    ship_pickup_fire(ship, index, ship->pickup, in->pickups);
            }
        }
        const TrackFace *next_face = face + 1;
        const Section *section = ship->section->prev;
        unsigned choice = 0; /* where retail's route choice ends */
        if (ship->last_section != ship->section) {
            for (unsigned i = 0; i < 4; ++i) section = section->next;
            choice = !section->branch ? 1 : !(section->branch->flags & 8) ? 2 : section->prev->branch ? 3 : 4;
            if (choice == 4) {
                /* Retail's discarded first-face walk has no state/GTE effect. */
                if (section->route == in->speed_class->route) {
                    ship->flags &= ~0x2000u;
                    choice = ship->autopilot_time_left != 0 ? 4 : in->route_progress[index] <= 50 ? 5
                        : ship->lap_number == in->finish_lap ? 6 : in->split_disabled ? 7 : 8;
                    if (choice == 8) ship->flags |= 0x2000;
                } else if ((int16_t)(ship_random_offset_peek(in->avoidance->random_a, in->avoidance->random_b) % 2) == 0) {
                    ship->flags |= 0x2000;
                    choice = 9;
                } else {
                    ship->flags &= ~0x2000u;
                    choice = 10;
                }
            }
        }
        const int32_t speed_before = ship->speed;
        section = ship->section->prev;
        for (unsigned i = 0; i < 4; ++i)
            section = section->branch && (section->branch->flags & 8) && (ship->flags & 0x2000) ? section->branch : section->next;
        const Section *next = section->next;
        section = ship->section;
        const unsigned banked = section->flags & 2 ? 1 : section->next->flags & 2 ? 2 : section->prev->flags & 2 ? 3
            : section->next->next->flags & 2 ? 4 : section->next->next->next->flags & 2 ? 5 : 0;
        const int32_t turn_scale = mul(scale, ship->autopilot_time_left == 0 ? 154 : 77);
        const int32_t turn = sra(mul(motion->rate[0], turn_scale), add(shift,6));
        if (pace) {
            ship->speed -= ship_abs(mul(speed_before, turn)) >> 14;
            if (motion->rate[1] < 0)
                ship->speed -= ship_abs(mul(ship->speed, sra(mul(motion->rate[1], mul(scale,77)), add(shift,6)))) >> 14;
        }
        if (banked) {
            direction.vx = sub(section->pos[0], section->prev->pos[0]);
            direction.vy = sub(section->pos[1], section->prev->pos[1]);
            direction.vz = sub(section->pos[2], section->prev->pos[2]);
        } else {
            direction.vx = sub(next->pos[0], section->pos[0]);
            direction.vy = sub(next->pos[1], section->pos[1]);
            direction.vz = sub(next->pos[2], section->pos[2]);
        }
        if (section->flags & 0x20) {
            next = next->next;
            direction.vx = sub(next->pos[0], section->pos[0]);
            direction.vy = sub(next->pos[1], section->pos[1]);
            direction.vz = sub(next->pos[2], section->pos[2]);
            if (pace) ship->speed -= ship->speed >> 5;
        }
        const int32_t length = ship_vector_magnitude(direction, in->gte);
        const int32_t *const dir[3] = {&direction.vx,&direction.vy,&direction.vz};
        for (unsigned a = 0; a < 3; ++a) {
            motion->dir[a] = divide(mul(*dir[a], ship->speed), length);
            motion->at[a] = add(section->pos[a],offset[a]);
            motion->toward[a] = add(next->pos[a],offset[a]);
        }
        motion->face = next_face;
        /* Pads only add speed, which the direction above has already taken. */
        int16_t lateral, longitudinal;
#ifdef SHIP_PSX
        /* Avoidance already stored the unclamped offset. Neither firing
         * nor choosing a route changes the ship's section or position. */
        if (path & 16)
            memcpy(&lateral, ship->track_lateral_offset_bytes, sizeof lateral);
        else
#endif
            ship_face_offsets(circuit, ships, (int16_t)index, &lateral, &longitudinal);
        if (pace && (face->flags & 0x20) && lateral < 0) ship->speed += pad;
        if (pace && (next_face->flags & 0x20) && lateral > 0) ship->speed += pad;
    } else {
        const Section *section = ship->section->next->next, *next = section->next;
        if (pace) ship->speed -= ship_abs(mul(ship->speed,motion->rate[0])) >> 14;
        direction = (VECTOR){sub(next->pos[0],section->pos[0]),sub(next->pos[1],section->pos[1]),sub(next->pos[2],section->pos[2]),0};
        const int32_t length = ship_vector_magnitude(direction,in->gte);
        motion->dir[0] = divide(mul(direction.vx,ship->speed),length);
        motion->dir[1] = 500;
        motion->dir[2] = divide(mul(direction.vz,ship->speed),length);
        for (unsigned a = 0; a < 3; ++a) { motion->at[a] = ship->section->pos[a]; motion->toward[a] = next->pos[a]; }
    }
}

/* A PAL update holds its steering line, so the heading error it leaves
 * the next update's losses carries the line's whole step: tracking a line
 * that moves Δ per update with turn retention 1 - a, PAL settles at Δ / a,
 * substeps that rebuild the line at Δ / (N (1 - (1 - a)^(1/N))). Scale the
 * rate the losses read back up by that ratio, so the field loses PAL's
 * speed in turns. */
static int16_t held_rate(ShipMotionStep step, int16_t rate, double turn)
{
    if (!ship_motion_split(step)) return rate;
    return (int16_t)lround(rate * (step.count * ship_motion_relaxation(step, turn)));
}

bool ship_ai_autopilot_actions(Ship *ships, int32_t index, const volatile ControlState *control,
                               const ShipAiControl *in)
{
    ship_view_toggle(index, control, &in->view);
    if (!(control->pressed_flags & 0x8000)) return false;
    Ship *ship = &ships[index];
    ship->handler = in->player;
    ship->rate[0] = 0;
    ship->autopilot_time_left = 0;
    if (index == in->viewed) {
        const ShipWeapons *weapons = in->pickups->weapons;
        ship_sound_effect_play(weapons->sound,weapons->spatial,20,128,15,15,256,(ShipSoundPhase){0,0});
    }
    return true;
}

void ship_ai_control(Ship *ships, int32_t index, const volatile ControlState *control,
                     const ShipAiControl *in)
{
    ShipAiMotion single;
    ShipAiMotion *motion = ship_motion_split(in->step) && in->motion ? &in->motion[index] : &single;
    motion->active = motion != &single;
    motion->handover = false;
    Ship *ship = checked_ship(ships, index);
    /* steer() turns yaw by rate[0] >> 3 grounded (rate[0] already scaled
     * by the gain), by error >> 4 airborne; pitch by rate[1] >> 4. */
    const double gain = ship_motion_split(in->step)
        ? ldexp(mul(in->speed_scale, 77), -(int)(((uint32_t)in->physics_shift + 6) & 31)) : 0;
    const bool flying = ship->flags & 0x10;
    motion->rate[0] = held_rate(in->step, ship->rate[0], flying ? 1.0 / 16 : gain / 8);
    motion->rate[1] = held_rate(in->step, ship->rate[1], flying ? 1.0 / 16 : gain / 16);
    const uint16_t speed = ship->speed;
    decide(ships, index, in, motion);
    if (motion->active) { /* PAL's speed change, spread over the update's steps */
        motion->pace = (int16_t)(uint16_t)(ship->speed - speed);
        ship->speed = (uint16_t)(speed + ship_motion_delta(in->step, motion->pace));
    }
    const Racer *racers = in->avoidance->racers;
    const ShipWeapons *weapons = in->pickups->weapons;
    const int32_t scale = in->speed_scale;
    const bool grounded = motion->grounded;
    int32_t kick[3] = {0};
    steer(ship, motion, in, in->step, kick);
    autopilot_floor(ship, motion, in);
    if (grounded && ship->autopilot_time_left > 0) {
        int32_t dot = 0;
        for (unsigned a = 0; a < 3; ++a)
            dot = add(dot,mul(sub(ship->section->next->pos[a],ship->section->pos[a]),ship->dir[a]));
        if (dot < 0) ship->flags &= ~8u;
        else ship->flags |= 8;
    }
    const bool autopilot = ship->autopilot_time_left > 0;
    if (autopilot && ((ship->section->flags & 2) || (ship->section->next && (ship->section->next->flags & 2))))
        ship->ai_jump_timer = 32;
    if (ship->ai_jump_timer > 0) --ship->ai_jump_timer;
    else ship->ai_jump_timer = 0;
    if (autopilot && ship->ai_jump_timer != 0) ship_vector_magnitude(ship->vel,in->gte);
    drift(ship, scale, in->step, kick);
    if (autopilot && !ship_ai_autopilot_actions(ships,index,control,in)) {
        if (ship->autopilot_time_left > 100 && sub(ship->autopilot_time_left,scale) < 101 &&
            ship_racer_type_zero_mode_one(racers,index))
            ship_sound_effect_play(weapons->sound,weapons->spatial,30,255,15,15,256,(ShipSoundPhase){0,0});
        ship->autopilot_time_left = sub(ship->autopilot_time_left,scale);
        if (ship->autopilot_time_left < 0) ship->autopilot_time_left = 0;
        if (ship->autopilot_time_left == 0) {
            const int16_t rate = ship->rate[0];
            if (rate * 20 > -ship->yaw_rate_limit && rate * 20 < ship->yaw_rate_limit) {
                ship->handler = in->player;
                ship->rate[0] = (int32_t)((uint32_t)(int32_t)rate << 4);
                if (motion->active) motion->handover = true; /* after the update's last substep */
                else ship->rate[2] *= 2;
            } else ship->autopilot_time_left = 1;
        }
    }
}
