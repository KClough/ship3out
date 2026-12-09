/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_runtime.h"
#include "hud_packets.h"
#include "ship_abort.h"

#include "transform_ops.h"
void ship_racers_reset(ShipRacerRuntime *runtime)
{
    if(runtime->count>runtime->capacity || runtime->capacity<11 || runtime->primary<0 ||
        (size_t)runtime->primary>=runtime->capacity || !runtime->callbacks.camera ||
        !runtime->callbacks.player || !runtime->callbacks.ai)abort();
    ship_hud_points_init(runtime->hud);
    for(u16 i=0;i<runtime->count;++i){Racer *r=&runtime->racers[i];
        ship_racer_feedback_reset(&r->feedback);r->local_view_slot=0;r->control_type=1;r->f39c=runtime->callbacks.camera;
        r->unknown_f4=256;r->unknown_374=320;r->unknown_376=256;r->unknown_378=512;r->unknown_37a=256;
        r->camera_left=runtime->parameters.b6c;r->camera_right=runtime->parameters.ba0;
        r->unknown_e0=0;r->destroyed=0;r->place=0;r->pickup_blink_timer=0;r->rival_arrow_frame=-1;r->rival_arrow_target_frame=-1;
        r->rival_arrow_step_ticks=0;r->checkpoint_time_remaining=0;r->unknown_104=0;r->route_icon_running=0;r->route_icon_closing=0;
        r->route_icon_substep=0;r->route_icon_phase=0;for(unsigned j=0;j<5;++j)r->lap_best_marks[j]=0;
    }
    runtime->extra=&runtime->racers[10];runtime->selected=runtime->active=&runtime->racers[runtime->primary];
    runtime->hud->active=runtime->active;runtime->hud->racers=runtime->racers;runtime->hud->display=runtime->display;
    ship_racer_projection(runtime->game,&runtime->parameters);
    for(u16 i=0;i<runtime->count;++i){Racer *r=&runtime->racers[i];
        if(i==runtime->primary || i==runtime->secondary){
            if(i==runtime->primary){r->local_view_slot=1;ship_camera_tracking_reset(runtime->tracking);}
            else r->local_view_slot=2;
            if(runtime->race_mode!=99){runtime->ships[i].handler=runtime->callbacks.player;r->control_type=0;}
        }else if(runtime->participant_mode!=2 && (i==runtime->excluded[0] || i==runtime->excluded[1])){
            r->local_view_slot=0;
            if(runtime->race_mode!=99){runtime->ships[i].handler=runtime->callbacks.player;r->control_type=0;}
        }else{r->control_type=1;if(runtime->race_mode!=99)runtime->ships[i].handler=runtime->callbacks.ai;}
        if(r->control_type==0 && r->participant_enabled==1){
            ship_view_position(r->camera->object,0,0,0);ship_transform_camera_rotation((TransformObject *)r->camera->object,0,0,0);
            ship_view_position(r->camera_transform,0,0,0);ship_transform_camera_rotation((TransformObject *)r->camera_transform,0,0,0);
            r->camera->object->rotation=(MATRIX *)r->camera_transform;
            if(runtime->race_mode!=99){r->camera=ship_camera_start(r->camera,runtime->ships[i].section);r->camera->rot[0]=runtime->ships[i].angle[0];}
        }
        r->held_pad_buttons=0;r->previous_pad_buttons=0;r->pressed_pad_buttons=0;r->unknown_dc=0;
        r->camera_sink=0;r->replay_camera_timer=0;r->unknown_104=0;
    }
    s32 number=1;
    for(s32 i=runtime->entrant_count-1;i>=0;--i){u8 slot=runtime->entrant_slots[i];
        if(slot>=runtime->count)abort();
        if(runtime->racers[slot].control_type==0)runtime->racers[slot].player_ordinal=number++;
    }
}
