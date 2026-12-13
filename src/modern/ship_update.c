/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "collision_vectors.h"
#include "ship_update.h"
#include "racer_effects.h"
#include <stddef.h>
#include <stdio.h>
#include "ship_abort.h"

/* This prefix contains only fixed-width fields before Racer's first native
 * pointer. Preserve the game's existing live control view, not a copied pad. */
_Static_assert(offsetof(Racer,recording_suppressed_actions)-offsetof(Racer,flags_0c)==sizeof(ControlState),
               "Racer control prefix must match ControlState");

static void check_index(int32_t index)
{
    if ((uint32_t)index>=15) {
        fprintf(stderr,"ship_update: reached ship/racer index %d outside 0..14\n",(int)index);
        abort();
    }
}

static bool player_alive(const Ship *ships, int32_t index, const ShipUpdate *in)
{
    return (uint32_t)index < 15 && (ships[index].flags & 0x40) && !(ships[index].flags_ec & 0x8000) &&
           in->controllers->player->damage->wrecks[index] == -1;
}

/* PAL 2X-8X: a player held by the countdown or carried back to the track
 * (rescue) keeps its substeps. */
static bool player_handler(void (*handler)())
{
    return handler == ship_player_control || handler == ship_track_return || handler == ship_start_control;
}

bool ship_update_player_active(const Ship *ships, int32_t index, const ShipUpdate *in)
{
    return player_alive(ships, index, in) && player_handler(ships[index].handler);
}

bool ship_update_player_substep_active(const Ship *ships, int32_t index, const ShipUpdate *in)
{
    return player_alive(ships, index, in) &&
           (player_handler(ships[index].handler) || ships[index].handler == ship_ai_control);
}

static void player(Ship *ships, int32_t index, const volatile ControlState *control, const ShipUpdate *in)
{
    const ShipPlayerControl *original = in->controllers->player;
    if (!(in->motion_players & (1u << index))) {
        ship_player_control(ships, index, control, original);
        return;
    }
    ShipPhysics physics = *original->physics;
    physics.surface.step = in->player_step;
    physics.steering_rate = ships[index].rate[0];
    ShipPlayerControl input = *original;
    input.physics = &physics;
    ship_player_control(ships, index, control, &input);
}

void ship_update_player_motion(Ship *ships, int32_t index, const ControlState *control, const ShipUpdate *in)
{
    if (!ship_update_player_substep_active(ships, index, in)) return;
    const Ship *ship = &ships[index];
    const VECTOR before = ship->pos;
    const ShipMotionStep step = in->controllers->player->physics->surface.step;
    if (ship->handler == ship_track_return) {
        ShipTrackReturn rescue = *in->controllers->rescue;
        rescue.step = step;
        ship_track_return(ships, index, control, &rescue);
    } else if (ship->handler == ship_start_control) {
        ShipStartControl start = *in->controllers->start;
        start.step = step;
        ship_start_control(ships, index, control, &start);
    } else {
        ship_player_control(ships, index, control, in->controllers->player);
    }
    const unsigned steps = step.count;
    const VECTOR motion = {(ship->pos.vx - before.vx) * (int32_t)steps,
                           (ship->pos.vy - before.vy) * (int32_t)steps,
                           (ship->pos.vz - before.vz) * (int32_t)steps, 0};
    ships[index].update_displacement = (int16_t)ship_vector_magnitude(motion, in->gte);
    const ShipListEntry entry = { .ship_index = (int16_t)index };
    ship_orientation(ships, in->racers, &entry, 1, in->selected, in->phase, in->circuit, in->gte);
}

static void controller(Ship *ships, int32_t index, const ShipUpdate *in)
{
    const volatile ControlState *control=(const volatile ControlState *)(const void *)&in->racers[index].flags_0c;
    void (*handler)()=ships[index].handler;
    const ShipControllers *owners=in->controllers;
    if (handler==ship_player_control) player(ships,index,control,in);
    else if (handler==ship_ai_control) {
        owners->ai->order_count=*in->count;
        ship_ai_control(ships,index,control,owners->ai);
    } else if (handler==ship_start_control) {
        ShipStartControl start=*owners->start;
        start.step=in->motion_players & (1u<<index) ? in->player_step : (ShipMotionStep){0};
        ship_start_control(ships,index,control,&start);
    } else if (handler==ship_ai_hover)
        ship_ai_hover(ships,index,owners->start->wander,owners->start->speed_scale,ship_ai_control);
    else if (handler==ship_track_return) {
        ShipTrackReturn rescue=*owners->rescue;
        rescue.step=in->motion_players & (1u<<index) ? in->player_step : (ShipMotionStep){0};
        ship_track_return(ships,index,control,&rescue);
    } else {
        fprintf(stderr,"ship_update: ship %d has no recognized native controller\n",(int)index);
        abort();
    }
}

void ship_update(Ship *ships, const ShipUpdate *in)
{
    int32_t active=0;
    for (unsigned i=0;i<15;++i) {
        if (!(ships[i].flags_ec & 0x8000)) ++active;
        else if (ship_racer_type_zero_mode_one(in->racers,(int32_t)i)) {
            check_index(in->viewed);
            ship_racer_reset_flags(in->racers,in->viewed);
        }
    }
    if (!active) return;
    ship_active_order(ships,in->laps,in->order,in->count,in->gte);
    *in->collision->probes=0;
    for (int16_t i=0;i<*in->count;++i) {
        const int32_t index=in->order[i].ship_index;
        check_index(index);
        Ship *ship=&ships[index];
        const int32_t x=ship->pos.vx,y=ship->pos.vy,z=ship->pos.vz;
        controller(ships,index,in);
        const ShipAiMotion *ai = in->controllers->ai ? in->controllers->ai->motion : NULL;
        const uint32_t steps = (in->motion_players & (1u << index)) || (ai && ai[index].active)
            ? in->player_step.count : 1;
        if (in->phase != 1 && in->player_step.count <= 1)
            ship_collision_scan(ships,index,in->order,*in->count,in->collision);
        const VECTOR motion={(int32_t)(((uint32_t)ship->pos.vx-(uint32_t)x)*steps),
                             (int32_t)(((uint32_t)ship->pos.vy-(uint32_t)y)*steps),
                             (int32_t)(((uint32_t)ship->pos.vz-(uint32_t)z)*steps),0};
        ship->update_displacement=(int16_t)ship_vector_magnitude(motion,in->gte);
    }
    /* Like phases 1..N-1, test pairs only after both ships have moved.
     * Retail's interleaved scan is retained for unsplit updates. */
    if (in->phase != 1 && in->player_step.count > 1)
        for (int16_t i = 0; i < *in->count; ++i)
            ship_collision_scan(ships, in->order[i].ship_index, in->order, *in->count, in->collision);
    ship_orientation(ships,in->racers,in->order,*in->count,in->selected,in->phase,in->circuit,in->gte);
}
