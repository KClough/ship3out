/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_wait(ShipFrame *frame)
{
    ship_psyz_advance_by(5);
    for(;;){
        ship_psyz_advance_atomic(2);
        ship_frame_enter(frame);
#if defined(SHIP_PSX_DYNAMIC) || defined(SHIP_PSX_HOLD)
        /* DMA may have finished before the scanline deadline. Never
         * hold interrupts masked while waiting for that deadline. */
        if(!frame->period && !frame->enabled)ship_frame_try_flip(frame);
#endif
        int32_t ready=frame->enabled;
#ifdef SHIP_PSX_DYNAMIC
        const int32_t tail = frame->tail;
        if (frame->period == 1) {
            /* A late field can coalesce two flips into one enabled bit.
             * Wait only for the previous display, not the one we just
             * queued: the CPU can already prepare the next packet page. */
            unsigned pending = 0;
            for (int i = (frame->tail + 1) & 7; i != frame->head; i = (i + 1) & 7)
                pending += frame->commands[i].kind == -1;
            ready = pending < 2;
        }
#endif
        ship_psyz_advance_by(1);
        ship_psyz_advance_atomic(2);
        ship_frame_leave(frame);
        ship_psyz_advance_atomic(2);
        if(ready)break;
#ifdef SHIP_PSX
        /* The unlocked queue signals readiness on DMA completion. */
        if(!frame->period)continue;
#ifdef SHIP_PSX_DYNAMIC
        if (frame->period == 1) {
            /* A VBlank can retire the older flip between leaving the
             * critical section and entering VSync(0). Wait for actual
             * queue progress with interrupts open, not another field. */
            while (((volatile ShipFrame *)frame)->tail == tail) {}
            continue;
        }
#endif
#endif
        ship_psyz_advance_atomic(2);
        VSync(0);
        ship_psyz_advance_atomic(2);
    }
    ship_psyz_advance_atomic(2);
    ship_frame_enter(frame);
    frame->enabled=0;
    ship_psyz_advance_atomic(2);
    ship_frame_leave(frame);
    ship_psyz_advance_by(3);
    ship_psyz_advance_atomic(2);
}
