/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame.h"
void ship_frame_mask(ShipFrame *frame,int32_t set_while_drawing)
{
    for(unsigned i=0;i<3;++i)SetDrawStp(&frame->masks[i],set_while_drawing);
    DrawPrim(&frame->masks[0]);
    DrawSync(0);
}
