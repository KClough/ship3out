/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "display.h"
void ship_display_dither(ShipDisplay *display,s32 enabled)
{
    display->dither_enabled=enabled;display->dither_bits=(enabled==1)<<9;
    for(unsigned i=0;i<2;++i){
        display->overlay[i].dr_env.code[3]=(display->overlay[i].dr_env.code[3]&~512u)|display->dither_bits;
        display->background[i].dr_env.code[3]=(display->background[i].dr_env.code[3]&~512u)|display->dither_bits;
    }
    for(unsigned i=0;i<12;++i)display->strips_and_tiles[i].dr_env.code[3]=
        (display->strips_and_tiles[i].dr_env.code[3]&~512u)|display->dither_bits;
    for(unsigned i=0;i<4;++i)display->quadrants[i].dr_env.code[3]=
        (display->quadrants[i].dr_env.code[3]&~512u)|display->dither_bits;
}
