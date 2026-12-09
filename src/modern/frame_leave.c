/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_leave(ShipFrame *frame)
{
    if(!frame->nesting)SwExitCriticalSection();
    else --frame->nesting;
}
