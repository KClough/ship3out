/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_internal.h"
#include "scene_record.h"
#include "scene_submit.h"
#include "ship_abort.h"

/* Keep the DMA completion and VBlank schedule even without a raster consumer. */
static ShipOrderingTag empty_draw = { .tag = 0xffffff };

void ship_frame_submit(ShipFrame *frame,DRAWENV *environment)
{
    DR_ENV *packet=&environment->dr_env;
    packet->code[6]=(packet->code[6]&0xff000000u)|frame->color[0]|
        ((uint32_t)frame->color[1]<<8)|((uint32_t)frame->color[2]<<16);
    ShipOrderingTag *head=&frame->buffers[frame->index].ot[1073];
#ifdef SHIP_DS3D
    {
        extern void ship_gpu_ot_range(const void *base, int count);
        ship_gpu_ot_range(frame->buffers[frame->index].ot, 1074);
    }
#endif
    ship_renderer_link(head,&frame->masks[frame->index]);
    ship_renderer_link(head,packet);
    ship_frame_enter(frame);
    int32_t tail=frame->head;
    if(tail!=frame->tail){
        ShipFrameCommand *command=&frame->commands[tail];
        if (ship_scene_classic && !frame->seek_only)
            ship_scene_classic_runs(frame->buffers[frame->index].ot,SCENE_CLASSIC_FINAL);
        const bool skip=SHIP_SCENE_AVAILABLE && (frame->seek_only || (ship_scene_on &&
            ship_scene_view(environment,frame->color,frame->skip_scene_draw,frame->skip_scene_ui)));
        ShipSkyProjection *sky = &frame->buffers[frame->index].sky;
        if (!skip && sky->pending)
            ship_sky_materialize(sky, &scene_grid_primitives[frame->index]);
        if (skip && !frame->seek_only && (frame->legacy_checkpoints || frame->retain_feedback)) {
            const uint32_t source = ship_scene_retain_view(head, sky, &scene_grid_primitives[frame->index]);
            int origin[2];
            if (source && frame->legacy_checkpoints && !ship_frame_redraw(source, origin)) abort();
        }
        frame->retain_feedback = false;
        command->draw=skip?&empty_draw:head;
        frame->head=(tail+1)&7;
        command->kind=(int16_t)frame->index;
        if(!frame->busy){frame->busy=1;ship_frame_start(frame,command);}
    }
    ship_frame_leave(frame);
}
