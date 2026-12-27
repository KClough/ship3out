/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_internal.h"

static void texture_transfer(RECT *rectangle, void *pixels)
{
    ship_frame_upload(ship_frame_current, rectangle, pixels);
}

ShipFrame *ship_frame_bind(ShipFrame *frame)
{
    ShipFrame *previous = ship_frame_current;
    ship_frame_current = frame;
    ship_texture_transfer = frame ? texture_transfer : NULL;
    return previous;
}

void ship_frame_upload(ShipFrame *frame,RECT *rectangle,void *pixels)
{
    ship_frame_enter(frame);
    int32_t tail=frame->head;frame->upload_pending=1;
    if(tail!=frame->tail){
        ShipFrameCommand *command=&frame->commands[tail];
        command->kind=-2;command->rectangle=rectangle;command->pixels=pixels;
        int32_t started=frame->busy;frame->head=(tail+1)&7;
        if(!started){frame->busy=1;LoadImage(rectangle,pixels);}
    }
    ship_frame_leave(frame);
    int32_t busy;
    do{
        DrawSync(0);ship_frame_enter(frame);
        busy=frame->upload_pending;ship_frame_leave(frame);
        /* A queued display barrier is released by VBlank, not DrawSync.
         * Original busy polling retires MIPS instructions and advances time;
         * native blocking waits must service that deadline explicitly. */
        if(busy==1)SHIP_FRAME_WAIT_FIELD();
    }while(busy==1);
}
