/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame.h"
void ship_frame_color(ShipFrame *frame,uint8_t first,uint8_t second,uint8_t third)
{
    frame->color[0]=first;frame->color[1]=second;frame->color[2]=third;
}
