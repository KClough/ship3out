/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "controller.h"
#include <kernel.h>
#include <string.h>
int32_t ship_controller_take(ShipControllerPoll *poll,ShipFrame *frame)
{
    int32_t taken=0;
    ship_frame_enter(frame);
    if(poll->published!=poll->read_index){
        memcpy(poll->current,poll->history[poll->read_index],sizeof poll->current);
        memcpy(poll->current_airbrakes, poll->history_airbrakes[poll->read_index], sizeof poll->current_airbrakes);
        poll->read_index=(poll->read_index+1)&15;
        taken=1;
    }
    ExitCriticalSection();
    return taken;
}
