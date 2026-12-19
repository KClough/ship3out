/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "racer_runtime.h"
#include "heap.h"
#include "ship_abort.h"
#include <string.h>
void ship_racers_init(ShipRacerRuntime *runtime)
{
    Racer *racers=runtime->racers;
    if(runtime->count>runtime->capacity || runtime->primary<0 || (size_t)runtime->primary>=runtime->capacity)abort();
    for(u16 i=0;i<runtime->count;++i){
        racers[i].participant_enabled=!(runtime->participant_mode!=2 && (i==runtime->excluded[0] || i==runtime->excluded[1]));
        if(i==runtime->primary || i==runtime->secondary){
            racers[i].recording.bits=ship_heap_alloc_rear(ship_active_heap,0x3000);
            if(!racers[i].recording.bits)abort();
            memset(racers[i].recording.bits,0,0x3000);
        }
    }
    Racer *first=&racers[runtime->primary];
    if(runtime->viewport_mode==1 || runtime->viewport_mode==2){
        if(runtime->secondary<0 || (size_t)runtime->secondary>=runtime->capacity)abort();
        Racer *second=&racers[runtime->secondary];
        first->geom_offset_x=second->geom_offset_x=runtime->viewport_mode==2?128:256;
        first->geom_offset_y=second->geom_offset_y=runtime->viewport_mode==2?128:64;
    }else if(runtime->viewport_mode==0){
        first->geom_offset_x=256;first->geom_offset_y=128;
    }
    racers[1].geom_offset_x=256;racers[1].geom_offset_y=128;
    ship_racers_reset(runtime);
}
