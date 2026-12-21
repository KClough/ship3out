/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_internal.h"
#ifdef SHIP_PSX_DYNAMIC
#include "psx.h"
#endif
#include <string.h>

static void flip(ShipFrame *frame, int32_t taken)
{
    frame->fields=0;frame->enabled=1;
    frame->shown_loading=frame->queued_loading[taken];
    frame->shown_pause=frame->queued_pause[taken];
    if(frame->commands[taken].display){
        PutDispEnv(frame->commands[taken].display);
        frame->shown_scene=frame->queued_scene[taken];
#ifndef SHIP_PSX
        frame->shown_puts=ship_psyz_display_puts();
        frame->menu_shown.count = frame->menu_queue[taken].count;
        frame->menu_shown.menu.view = frame->menu_queue[taken].menu.view;
        const size_t size = link_menu_bytes(frame->menu_shown.count, frame->menu_shown.menu.view);
        if (size) memcpy(&frame->menu_shown.menu, &frame->menu_queue[taken].menu, size);
#endif
    }
    frame->tail=taken;
    taken=(taken+1)&7;
    if(taken==frame->head)frame->busy=0;
    else ship_frame_start(frame,&frame->commands[taken]);
}

static bool flip_ready(ShipFrame *frame)
{
    const int32_t taken=(frame->tail+1)&7;
    /* DMA must be retired. Only flip a terminal barrier, never dispatch a
     * pending interrupt or bypass a loading display. */
    if(frame->busy && taken!=frame->head && ((taken+1)&7)==frame->head &&
       frame->commands[taken].kind==-1 && frame->commands[taken].display &&
       !frame->queued_loading[taken]){
        flip(frame,taken);
        return true;
    }
    return false;
}

void ship_frame_frontend_boundary(ShipFrame *frame)
{
    frame->menu_flipped |= flip_ready(frame);
}

void ship_frame_flush_race(ShipFrame *frame)
{
    /* A live race can take over with an older PAL flip ahead of its new
     * scene. Drain the ordered queue, not just a terminal display barrier:
     * leaving the older barrier there blocks the new frame on VBlank. */
    while (frame->busy) {
        Psyz_GpuField();
        if (!frame->busy) break;
        const int32_t taken = (frame->tail + 1) & 7;
        assert(taken != frame->head && frame->commands[taken].kind == -1);
        flip(frame, taken);
    }
}

void ship_frame_try_flip(ShipFrame *frame)
{
    int32_t taken=(frame->tail+1)&7;
    if(!frame->busy || taken==frame->head || frame->commands[taken].kind!=-1)return;
#if defined(SHIP_PSX_DYNAMIC) || defined(SHIP_PSX_HOLD)
    /* Counter 1 counts scanlines. Recover at most a quarter PAL field
     * after a late flip. A long stall starts a fresh timeline. */
#ifdef SHIP_PSX_DYNAMIC
    const unsigned lines60 = psx_ntsc ? 262 : 261;
    const unsigned interval = psx_fps == PSX_FPS_30 ? 2 * lines60 : psx_fps == PSX_FPS_60 ? lines60 : 0;
#else
    enum { interval = 522 };
#endif
    if (!frame->period && interval) {
        enum { field = 314, recovery = field / 4 };
        const uint16_t now = (uint16_t)GetRCnt(RCntCNT1);
        const uint16_t elapsed = now - frame->flip_line;
        if (frame->paced && elapsed < interval) return;
        unsigned credit = 0;
        if (interval > field && frame->paced && frame->recover && elapsed < interval + field) {
            const unsigned late = elapsed - interval;
            credit = late < recovery ? late : recovery;
        }
        frame->flip_line = now - credit;
        frame->paced = true;
    } else frame->paced = false;
#endif
    flip(frame,taken);
}

void ship_frame_vblank(void)
{
    ShipFrame *frame=ship_frame_current;assert(frame);
    ship_frame_enter(frame);
#ifdef SHIP_PSX_DYNAMIC
    /* At 60 Hz the callback can be up to four sixths of a 20 ms
     * deadline late. Anchor interpolation to the deadline itself. */
    psx_field_line = (uint16_t)(GetRCnt(RCntCNT1) - psx_field_phase * 52);
#endif
    if(frame->menu_flipped) frame->menu_flipped=false;
    else {
        frame->fields=(int32_t)((uint32_t)frame->fields+1);
        if(frame->fields>=(frame->fast_menu?1:frame->period))
            ship_frame_try_flip(frame);
    }
    ship_frame_leave(frame);
}
