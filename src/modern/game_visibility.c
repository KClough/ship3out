/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_renderer.h"
#include "ship_abort.h"
void ship_game_visibility(ShipGameRenderer *game, s32 first_mode, ViewCamera *first,
                         s32 second_mode, ViewCamera *second)
{
    game->frame+=4;game->cameras[0]=first;game->cameras[1]=second;
    ViewCamera *camera[2]={first,second};s32 modes[2]={first_mode,second_mode};
    for(unsigned slot=0;slot<2;++slot){
        if(!camera[slot])continue;
        s32 direction=modes[slot]==0?ship_game_camera_direction(game->circuit,camera[slot]):2;
        game->directions[slot]=direction;
        const Section *view=camera[slot]->section;
        for(s16 i=0;i<view->visibility_counts[direction];++i){
            u16 word=view->visibility_lists[direction][i];unsigned start=word&0x3ff,n=((word>>10)&7)+1;
            if(start+n>(u32)game->circuit->circuit.section_count)abort();
            for(unsigned j=0;j<n;++j){
                Section *section=&game->circuit->circuit.sections[start+j];
                section->visibility_stamp=game->frame|(slot==0?1:section->visibility_stamp==(game->frame|1)?3:2);
            }
        }
    }
}
