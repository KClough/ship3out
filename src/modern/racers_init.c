/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_runtime.h"
#include "ship_abort.h"
#include <string.h>
void ship_racers_init(ShipRacerRuntime *runtime)
{
    Racer *racers=runtime->racers;ShipDisplay *display=runtime->display;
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
        DRAWENV *bank=runtime->viewport_mode==2?display->quadrants:display->strips_and_tiles;
        first->drawenv_page_1=&bank[0];first->drawenv_page_0=&bank[2];
        second->drawenv_page_1=&bank[1];second->drawenv_page_0=&bank[3];
        first->geom_offset_x=second->geom_offset_x=runtime->viewport_mode==2?128:256;
        first->geom_offset_y=second->geom_offset_y=runtime->viewport_mode==2?128:64;
    }else if(runtime->viewport_mode==0){
        first->drawenv_page_0=&display->background[0];first->drawenv_page_1=&display->background[1];
        first->geom_offset_x=256;first->geom_offset_y=128;
    }
    racers[1].drawenv_page_0=&display->overlay[0];racers[1].drawenv_page_1=&display->overlay[1];
    racers[1].geom_offset_x=256;racers[1].geom_offset_y=128;
    ship_racers_reset(runtime);
}
