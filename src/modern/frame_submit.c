/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame_internal.h"
#include "scene_record.h"

/* Retire through the same DMA completion and VBlank schedule, without walking
 * the classic ordering table or touching its render target. The table stays
 * built for ship_frame_redraw. */
static ShipOrderingTag empty_draw = { .tag = 0xffffff };

void ship_frame_submit(ShipFrame *frame,DRAWENV *environment)
{
    DR_ENV *packet=&environment->dr_env;
    packet->code[6]=(packet->code[6]&0xff000000u)|frame->color[0]|
        ((uint32_t)frame->color[1]<<8)|((uint32_t)frame->color[2]<<16);
    ShipOrderingTag *head=&frame->buffers[frame->index].ot[1073];
    ship_renderer_link(head,&frame->masks[frame->index]);
    ship_renderer_link(head,packet);
    ship_frame_enter(frame);
    int32_t tail=frame->head;
    if(tail!=frame->tail){
        ShipFrameCommand *command=&frame->commands[tail];
        const bool skip=ship_scene_on && ship_scene_view(environment,frame->color,
            frame->skip_scene_draw,frame->skip_scene_ui);
        command->draw=skip?&empty_draw:head;
        command->skipped=skip;
        command->sequence=++frame->sequence;
        frame->head=(tail+1)&7;
        command->kind=(int16_t)frame->index;
        if(!frame->busy){frame->busy=1;ship_frame_start(frame,command);}
    }
    ship_frame_leave(frame);
}
