/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "ship_collision.h"
#include "ship_geometry.h"
#include "ship_neighbor.h"
#include "full_effects.h"
#include "gte_native.h"
#include "gte_state.h"
#include "racer_effects.h"
#include "racer_state.h"
#include "random_records.h"
#include "sound_geometry.h"
#include <stdio.h>
#include "ship_abort.h"

static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t sub(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }
static int32_t mul(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }

static void check_index(int32_t index)
{
    if ((uint32_t)index >= 15) {
        fprintf(stderr,"ship_pair_collision: reached racer/ship index %d outside 0..14\n",(int)index);
        abort();
    }
}

static void proximity_overflow(void)
{
    fprintf(stderr,"ship_pair_collision: squared proximity takes retail's signed ADD trap\n");
    abort();
}

#ifndef SHIP_PSX
static int32_t trapping_add(int32_t a, int32_t b)
{
    const int64_t sum = (int64_t)a + b;
    if (sum < INT32_MIN || sum > INT32_MAX) proximity_overflow();
    return (int32_t)sum;
}
#endif

static int32_t divide(int32_t value, int32_t divisor)
{
    if (!divisor || (value == INT32_MIN && divisor == -1)) {
        fprintf(stderr,"ship_pair_collision: %d / %d takes retail's division trap\n",(int)value,(int)divisor);
        abort();
    }
    return value / divisor;
}

void ship_pair_collision(Ship *ships, int32_t first, int32_t second, const ShipCollision *in)
{
    check_index(first); check_index(second);
    Gte *previous = ship_psyz_gte_bind(in->gte);
    Ship *a = &ships[first], *b = &ships[second];
    const int32_t delta[3] = {sub(a->pos.vx,b->pos.vx),sub(a->pos.vy,b->pos.vy),sub(a->pos.vz,b->pos.vz)};
#ifdef SHIP_PSX
    /* SQR0 squares signed IR halfwords: all terms are nonnegative and
     * the total is at most 3 * 2^30. Bit 31 catches either ADD trap. */
    const int32_t distance = gte_square_sum(in->gte, delta[0] >> 3, delta[1] >> 3, delta[2] >> 3, 0);
    if (distance < 0) proximity_overflow();
#else
    for (unsigned axis = 0; axis < 3; ++axis) gte_write_data(in->gte,9+axis,delta[axis] >> 3);
    gte_execute(in->gte,SHIP_GTE_SQR0);
    const int32_t distance = trapping_add(trapping_add(gte_read_data(in->gte,25),gte_read_data(in->gte,26)),gte_read_data(in->gte,27));
#endif
    const ShipWallResponse *response = in->response;
    const ShipDamage *damage = response->damage;
    const Racer *racers = damage->racers;
    int32_t hit = 0;
    bool probed = false;
    const bool type_first = ship_racer_type_zero(racers,first);
    const bool type_zero = type_first || ship_racer_type_zero(racers,second);
    if (type_zero) {
        if (distance < 0x3840) {
            *in->probes = add(*in->probes,1);
            probed = *in->probes == 1;
            if (probed) hit = ship_models_intersect(second,first,ships,in->models,in->gte);
            else if (distance < 0x1900) hit = 1;
        }
    } else if (distance < 0x1900) hit = 1;
    if (hit != 1) {
        a->flags &= ~0x80u; b->flags &= ~0x80u;
        ship_psyz_gte_bind(previous);
        return;
    }
    const bool type_second = ship_racer_type_zero(racers,second);
#ifdef SHIP_PSX_2MB
    /* Stock hardware runs whole PAL updates; race_physics_bind never
     * supplies substep contact times. */
    const ShipMotionStep step_a = {0}, step_b = {0};
    const bool mixed = false;
#else
    const ShipMotionStep none = {0};
    const ShipMotionStep step_a = in->contacts && (in->substepped & (1u << first)) ? in->step : none;
    const ShipMotionStep step_b = in->contacts && (in->substepped & (1u << second)) ? in->step : none;
    const bool mixed = step_a.count && step_b.count && type_first != type_second;
    if (in->contacts) {
        const int32_t hi = first > second ? first : second;
        const int32_t lo = first > second ? second : first;
        int64_t *next = &in->contacts->next[hi * (hi + 1) / 2 + lo];
        const int64_t now = ship_motion_time(in->frame, in->step);
        if (now < *next) {
            a->flags |= 0x80; b->flags |= 0x80;
            ship_psyz_gte_bind(previous);
            return;
        }
        /* Player/AI: a full 40 ms from impact, even across a frame boundary.
         * Other pairs retain one response per PAL update. */
        *next = mixed ? now + SHIP_MOTION_UNITS : ((int64_t)in->frame + 1) * SHIP_MOTION_UNITS;
    }
#endif

    const int32_t mass_b = type_second ? b->mass : b->mass * 2;
    const int32_t mass_a = type_first ? a->mass : a->mass * 2;
    const int32_t velocity_b[3] = {b->vel.vx,b->vel.vy,b->vel.vz};
    const int32_t velocity_a[3] = {a->vel.vx,a->vel.vy,a->vel.vz};
    int32_t merged[3], half_b[3], half_a[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        merged[axis] = divide(add(mul(velocity_b[axis],mass_b),mul(velocity_a[axis],mass_a)),add(mass_b,mass_a));
        half_b[axis] = sub(merged[axis],velocity_b[axis]) >> 1;
        half_a[axis] = sub(merged[axis],velocity_a[axis]) >> 1;
    }
    int32_t *const pos_b[3] = {&b->pos.vx,&b->pos.vy,&b->pos.vz};
    int32_t *const pos_a[3] = {&a->pos.vx,&a->pos.vy,&a->pos.vz};
    int32_t *const vel_b[3] = {&b->vel.vx,&b->vel.vy,&b->vel.vz};
    int32_t *const vel_a[3] = {&a->vel.vx,&a->vel.vy,&a->vel.vz};
    int32_t separation[3];
    if (mixed) {
        /* PAL backs out a whole incoming drift before computing repulsion.
         * Do that only in the separation vector. Start outgoing motion at
         * the actual contact, without rewinding either ship. */
        for (unsigned axis = 0; axis < 3; ++axis) {
            const int32_t incoming = sub(ship_signed_shift(velocity_a[axis],6),
                                         ship_signed_shift(velocity_b[axis],6));
            separation[axis] = sub(delta[axis],incoming);
        }
    } else {
        for (unsigned axis = 0; axis < 3; ++axis)
            *pos_b[axis] = sub(*pos_b[axis],ship_motion_delta(step_b,ship_signed_shift(*vel_b[axis],6)));
        for (unsigned axis = 0; axis < 3; ++axis) {
            *pos_a[axis] = sub(*pos_a[axis],ship_motion_delta(step_a,ship_signed_shift(*vel_a[axis],6)));
            separation[axis] = sub(*pos_a[axis],*pos_b[axis]);
        }
    }
    /* Keep component stores sequenced when first == second. */
    *vel_b[0]=add(merged[0],half_b[0]); *vel_b[1]=add(merged[1],half_b[1]);
    *vel_b[2]=add(merged[2],half_b[2]); *vel_a[0]=add(merged[0],half_a[0]);
    *vel_a[1]=add(merged[1],half_a[1]); *vel_a[2]=add(merged[2],half_a[2]);
    for (unsigned axis = 0; axis < 3; ++axis) *vel_a[axis] = add(*vel_a[axis],mul(separation[axis],4));
    for (unsigned axis = 0; axis < 3; ++axis) *vel_b[axis] = sub(*vel_b[axis],mul(separation[axis],4));
    if (!mixed) {
        for (unsigned axis = 0; axis < 3; ++axis)
            *pos_b[axis] = add(*pos_b[axis],ship_motion_delta(step_b,ship_signed_shift(*vel_b[axis],6)));
        for (unsigned axis = 0; axis < 3; ++axis)
            *pos_a[axis] = add(*pos_a[axis],ship_motion_delta(step_a,ship_signed_shift(*vel_a[axis],6)));
    }
    if (in->pushed) { in->pushed[first] |= 1u << second; in->pushed[second] |= 1u << first; } /* dev: */
    if (!(a->flags & 0x80) && !(b->flags & 0x80)) {
        const VECTOR midpoint = {add(a->pos.vx,b->pos.vx) >> 1,add(a->pos.vy,b->pos.vy) >> 1,add(a->pos.vz,b->pos.vz) >> 1,0};
        ship_damage(damage,130,first,0);
        ship_damage(damage,130,second,0);
        const bool sound_first = ship_racer_type_zero(racers,first);
        if (sound_first || ship_racer_type_zero(racers,second)) {
            check_index(in->viewed);
            ship_sound_position_play(damage->sound,damage->spatial,0,(int16_t)ship_random_signed(response->random),midpoint,response->first,6400);
            if (response->second) {
                check_index(in->other_viewed);
                ship_sound_position_play(damage->sound,damage->spatial,0,(int16_t)ship_random_signed(response->random),midpoint,response->second,6400);
            }
        }
        const VECTOR velocity = {a->vel.vx >> 6,a->vel.vy >> 6,a->vel.vz >> 6,0};
        const Racer *viewed = NULL, *other = NULL;
        if (in->viewed != -1) { check_index(in->viewed); viewed=&racers[in->viewed]; }
        bool visible = ship_racer_button_held(a->view_mask,viewed);
        if (visible && response->second) {
            if (in->other_viewed != -1) { check_index(in->other_viewed); other=&racers[in->other_viewed]; }
            visible = ship_racer_button_held(a->view_mask,other);
        }
        if (visible) {
            ship_effect_debris_spawn(response->debris,response->random,8,&midpoint,&velocity,NULL);
        } else if (in->full && ship_full_effect_view(a, racers, first, in->viewed, in->visibility_mode) &&
                   (!response->second || ship_full_effect_view(a, racers, first, in->other_viewed, in->visibility_mode))) {
            ship_effect_debris_spawn(&in->full->debris.debris, &in->full->random, 8, &midpoint, &velocity, NULL);
        }
    }
    a->flags |= 0x80; b->flags |= 0x80;
    ship_psyz_gte_bind(previous);
}

void ship_collision_scan(Ship *ships, int32_t index, const ShipListEntry *order, int16_t count, const ShipCollision *in)
{
    const int32_t rival = ship_neighbor(ships,order,count,index,0x8000);
    if (rival != -1) ship_pair_collision(ships,rival,index,in);
}
