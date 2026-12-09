/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "start_control.h"
#include "ship_control.h"
#include "player_control.h"
#include "ai_control.h"
#include "racer_effects.h"
#include <libgte.h>
#include <stdio.h>
#include "ship_abort.h"

static void check_index(int32_t index)
{
    if ((uint32_t)index >= 15) {
        fprintf(stderr,"ship_start_control: reached ship/racer index %d outside 0..14\n",(int)index);
        abort();
    }
}

void ship_start_control(Ship *ships, int32_t index, const volatile ControlState *control,
                        const ShipStartControl *in)
{
    check_index(in->viewed);
    if (ships[in->viewed].flags_ec & 0x8000) {
        return;
    }
    check_index(index);
    Ship *ship=&ships[index];
    ShipMotionStep step=in->step;
    const bool first=step.phase==0;
    const int32_t before=first ? ship->timer : ship->timer+in->speed_scale;
    if (first) {
        in->wander[index]=0;
        if (ship->timer==0x14c) ship->phase0=ship->pos.vy;
        check_index(ship->ship_index);
        ship_start_countdown(ship,in->view.racers,in->speed_scale,in->countdown);
        /* The release hands over at the next update, as PAL's does: its
         * update ramps whole here. */
        if (ship->timer<=0) step=(ShipMotionStep){0};
    }
    int32_t phase=(int32_t)((uint32_t)(ship->timer >> 1)*80u);
    if (step.count>1) {
        /* The bob between the update's two PAL heights, at the step's end. */
        const int32_t from=(int32_t)((uint32_t)(before >> 1)*80u);
        phase+=(from-phase)*(int32_t)(step.count-1-step.phase)/(int32_t)step.count;
    }
    ship->pos.vy=(int32_t)((uint32_t)ship->phase0+(uint32_t)(rsin(phase) >> 7));
    const uint32_t shift=(uint32_t)in->physics_shift & 31u;
    if (control->flags & 0x4000) {
        if (ship->angle[1]>=-63)
            ship->angle[1]=(int16_t)((uint32_t)ship->angle[1]-(uint32_t)ship_motion_delta(step,in->speed_scale >> shift));
    } else if (ship->angle[1]<0) {
        const int32_t dip=(int32_t)((uint32_t)in->speed_scale*2u) >> shift;
        ship->angle[1]=(int16_t)((uint32_t)ship->angle[1]+(uint32_t)ship_motion_delta(step,dip));
    }
    if (first && ship->timer<=0) {
        if (ship->flags & 0x40) {
            ship->timer=75; ship->handler=ship_player_control;
            *in->launch=0; *in->started=1;
        } else ship->handler=ship_ai_control;
    }
    if (ship->flags & 0x40) {
        ship_airbrakes_step(ship, &control->flags, in->airbrakes ? in->airbrakes[index] : 0, step);
        if (first) ship_view_toggle(index,control,&in->view);
    }
    const int32_t ramp=ship_motion_delta(step,19);
    if (control->flags & 2) {
        int32_t level=((uint32_t)control->throttle_axis*5u) >> 2;
        if (level>=256) level=255;
        int32_t target=ship->base_max_thrust*level/200;
        if (ship->base_max_thrust<target) target=ship->base_max_thrust;
        if (level>0) {
            if (target>=ship->thrust_scalar) {
                const int32_t difference=target-ship->thrust_scalar;
                ship->thrust_scalar=(int16_t)(ship->thrust_scalar+(difference<ramp ? difference : ramp));
            } else ship->thrust_scalar=(int16_t)(ship->thrust_scalar-ramp);
        } else if (ship->thrust_scalar>=ramp)
            ship->thrust_scalar=(int16_t)(ship->thrust_scalar-ramp);
    } else {
        if (control->flags & 0x4000) ship->thrust_scalar=(int16_t)(ship->thrust_scalar+ramp);
        else if (ship->thrust_scalar>=ramp) ship->thrust_scalar=(int16_t)(ship->thrust_scalar-ramp);
        if (ship->thrust_scalar>ship->base_max_thrust) ship->thrust_scalar=ship->base_max_thrust;
    }
    if (step.count>1 && step.phase+1<step.count) return;
    if (ship_racer_type_zero_mode_one(in->view.racers,index)) {
        const int32_t limit=ship->base_max_thrust >> 3;
        if (ship->thrust_scalar>=limit*5 && ship->thrust_scalar<limit*6)
            ship_racer_feedback_effect(&in->view.racers[index].feedback,0x5a00,1,0xcc);
    }
}
