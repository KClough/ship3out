/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_wait(ShipFrame *frame)
{
    ship_psyz_advance_by(5);
    for(;;){
        ship_psyz_advance_atomic(2);
        ship_frame_enter(frame);
#ifdef SHIP_PSX_30FPS
        /* DMA may have finished before the scanline deadline. Never
         * hold interrupts masked while waiting for that deadline. */
        if(!frame->period && !frame->enabled)ship_frame_try_flip(frame);
#endif
        int32_t ready=frame->enabled;
        ship_psyz_advance_by(1);
        ship_psyz_advance_atomic(2);
        ship_frame_leave(frame);
        ship_psyz_advance_atomic(2);
        if(ready)break;
#ifdef SHIP_PSX
        /* The unlocked queue signals readiness on DMA completion. */
        if(!frame->period)continue;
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
