/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "controller.h"
void ship_controller_delay(ShipControllerPoll *poll,ShipFrame *frame,int32_t delay)
{
    ship_frame_enter(frame);
    poll->delay=delay;poll->counter=0;
    ship_frame_leave(frame);
}
