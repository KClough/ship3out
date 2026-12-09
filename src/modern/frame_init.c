/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_init(ShipFrame *frame)
{
    assert(ship_frame_current==frame && frame->count>0 && frame->count<=3);
    ship_frame_mask(frame,0);
    frame->enabled=1;frame->fields=0;frame->period=2;frame->busy=0;
    for(int32_t i=0;i<frame->count;++i){
        frame->buffers[i].claimed=0;
        ClearOTagR(frame->buffers[i].ot,1074);
    }
    frame->head=1;frame->tail=0;
    frame->previous_draw=(void (*)(void))DrawSyncCallback(ship_frame_complete);
    SetDispMask(1);
}
