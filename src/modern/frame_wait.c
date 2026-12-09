/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_wait(ShipFrame *frame)
{
    ship_psyz_advance_by(5);
    for(;;){
        ship_psyz_advance_atomic(2);
        ship_frame_enter(frame);
        int32_t ready=frame->enabled;
        ship_psyz_advance_by(1);
        ship_psyz_advance_atomic(2);
        ship_frame_leave(frame);
        ship_psyz_advance_atomic(2);
        if(ready)break;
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
