/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "controller.h"
void ship_controller_publish(ShipControllerPoll *poll,ShipFrame *frame)
{
    ship_frame_enter(frame);
    poll->published=poll->write_index;
    ship_frame_leave(frame);
}
