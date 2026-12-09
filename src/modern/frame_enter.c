/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_enter(ShipFrame *frame)
{
    const bool enabled=ship_psyz_interrupts_enabled();
    if(!enabled)++frame->nesting;
    else{frame->nesting=0;SwEnterCriticalSection();}
}
