/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "controller.h"
int32_t ship_controller_clock(ShipControllerPoll *poll,ShipFrame *frame)
{
    ship_frame_enter(frame);
    int32_t clock=poll->clock;
    ship_frame_leave(frame);
    return clock;
}
