/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_claim(ShipFrame *frame)
{
    int32_t found=0;
    while(!found){
        ship_frame_enter(frame);
        int32_t i=0;
        for(;i<frame->count;++i){
            if(!frame->buffers[i].claimed){
                frame->index=i;frame->buffers[i].claimed=1;found=1;break;
            }
        }
        ship_frame_leave(frame);
        if(!found)SHIP_FRAME_WAIT_FIELD();
    }
    frame->primitive_count=0;frame->primitive_base=frame->index*300;
    ShipFrameBuffer *buffer=&frame->buffers[frame->index];
#ifdef SHIP_DS3D
    frame->renderer->track_view=NULL;
#endif
    buffer->sky.pending=false;
    frame->renderer->packets=buffer->packets;frame->renderer->quads=buffer->quads;
    frame->renderer->split=buffer->triangles;frame->renderer->ot=buffer->ot;
    ClearOTagR(buffer->ot,1074);
}
