#ifndef SHIP_MODERN_FRAME_INTERNAL_H
#define SHIP_MODERN_FRAME_INTERNAL_H
#include "frame.h"
#include <libapi.h>
#include <libetc.h>
#include "pal.h"
#include <assert.h>

/* Native blocking waits service the next field deadline explicitly. */
#define SHIP_FRAME_WAIT_FIELD() ship_psyz_advance_to(ship_psyz_clock()->next_field)

static inline void ship_frame_start(ShipFrame *frame,ShipFrameCommand *command)
{
    if(command->kind==-2)LoadImage(command->rectangle,command->pixels);
    else if(command->kind!=-1){
        assert(command->kind>=0 && command->kind<frame->count);
        DrawOTag(command->draw);
    }
}
#endif
