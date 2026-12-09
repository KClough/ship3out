/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_reset(ShipFrame *frame)
{
    for(;;){
        ship_frame_enter(frame);int32_t ready=!frame->busy;ship_frame_leave(frame);
        if(ready)break;
        VSync(0);
    }
    frame->fields=0;frame->enabled=1;frame->period=2;frame->busy=0;
    for(int32_t i=0;i<frame->count;++i){
        frame->buffers[i].claimed=0;ClearOTagR(frame->buffers[i].ot,1074);
    }
    frame->index=0;frame->head=1;frame->tail=0;
}
