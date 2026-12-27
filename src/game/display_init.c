/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "display.h"
#include <libetc.h>
#include <libgte.h>
#include <psyz/gte.h>
#include "ship_abort.h"

void ship_geometry_init(void)
{
    InitGeom();Psyz_GteCtrlWrite(29,1365);Psyz_GteCtrlWrite(30,1024);
    SetGeomOffset(256,128);SetGeomScreen(256);
}

void ship_display_init(ShipDisplay *display)
{
    if(display->packet_capacity<81920 || !display->packets[0] || !display->packets[1] ||
        !display->ot[0] || !display->ot[1])abort();
    ship_geometry_init();
#ifndef SHIP_PSX
    SetVideoMode(1);
#endif
    for(unsigned i=0;i<2;++i){
        SetDefDispEnv(&display->display[i],0,i*256,512,256);
        display->display[i].screen=(RECT){16,18,256,256};
    }
    for(unsigned i=0;i<2;++i){
        SetDefDrawEnv(&display->background[i],0,(1-i)*256,512,256);
        SetDefDrawEnv(&display->overlay[i],0,(1-i)*256,512,256);
        display->background[i].isbg=1;display->background[i].dtd=0;
        display->overlay[i].isbg=0;display->overlay[i].dtd=0;
    }
    for(unsigned i=0;i<4;++i){
        DRAWENV *strip=&display->strips_and_tiles[i],*quadrant=&display->quadrants[i];
        SetDefDrawEnv(strip,0,i*128,512,128);strip->isbg=1;strip->dtd=0;
        SetDefDrawEnv(quadrant,(i&1)*256,(i>>1)*256,256,256);quadrant->isbg=1;quadrant->dtd=0;
    }
    for(unsigned i=0;i<8;++i){DRAWENV *tile=&display->strips_and_tiles[4+i];
        SetDefDrawEnv(tile,(i&1)*256,(i>>1)*128,256,128);tile->isbg=1;tile->dtd=0;
    }
    for(unsigned i=0;i<2;++i){PutDrawEnv(&display->overlay[i]);DrawSync(0);display->overlay[i].dr_env.code[5]|=1;}
    for(unsigned i=0;i<2;++i)PutDrawEnv(&display->background[i]);
    for(unsigned i=0;i<4;++i)PutDrawEnv(&display->strips_and_tiles[i]);
    for(unsigned i=0;i<4;++i)PutDrawEnv(&display->quadrants[i]);
    for(unsigned i=0;i<8;++i)PutDrawEnv(&display->strips_and_tiles[4+i]);
    ship_display_dither(display,0);
}
