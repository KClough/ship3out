/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_internal.h"
#include "scene_record.h"
#include <string.h>
void ship_frame_barrier(ShipFrame *frame,DISPENV *environment)
{
    ship_frame_enter(frame);
    int32_t tail=frame->head;
    const bool queued=tail!=frame->tail;
    if(queued){
        ShipFrameCommand *command=&frame->commands[tail];
        command->kind=-1;command->display=environment;
        frame->queued_loading[tail]=frame->loading && *frame->loading;
        frame->queued_pause[tail]=frame->pause_menu;
        frame->queued_scene[tail]=ship_scene_on?ship_scene_close(environment):0;
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
        frame->menu_queue[tail].count = frame->menu_pending.count;
        frame->menu_queue[tail].menu.view = frame->menu_pending.menu.view;
        const size_t size = link_menu_bytes(frame->menu_pending.count, frame->menu_pending.menu.view);
        if (size) memcpy(&frame->menu_queue[tail].menu, &frame->menu_pending.menu, size);
#endif
        frame->head=(tail+1)&7;frame->busy=1;
#ifdef SHIP_PSX
        /* DMA can finish before the display command is enqueued. */
        if(!frame->period)ship_frame_try_flip(frame);
#endif
    }else if(ship_scene_on)ship_scene_discard();
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    frame->menu_pending.count = 0;
    frame->menu_pending.menu.view = 0;
#endif
    ship_frame_leave(frame);
}
