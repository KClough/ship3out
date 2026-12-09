/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_complete(void)
{
    ShipFrame *frame=ship_frame_current;assert(frame);
    ship_frame_enter(frame);
    if(frame->busy){
        int32_t index=(frame->tail+1)&7;
        if(index!=frame->head){
            ShipFrameCommand *current=&frame->commands[index];
            if(current->kind!=-1){
                frame->tail=index;index=(index+1)&7;
                if(index==frame->head)frame->busy=0;
                else ship_frame_start(frame,&frame->commands[index]);
                if(current->kind==-2)frame->upload_pending=0;
                else frame->buffers[current->kind].claimed=0;
            }
        }
    }
    ship_frame_leave(frame);
}
