/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frame_internal.h"
void ship_frame_restore_draw(const ShipFrame *frame)
{
    DrawSyncCallback(frame->previous_draw);
}
