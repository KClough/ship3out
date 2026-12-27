#ifndef SHIP_GAME_FRAME_INTERNAL_H
#define SHIP_GAME_FRAME_INTERNAL_H
#include "frame.h"
#include <libapi.h>
#include <libetc.h>
#include "pal.h"
#include <assert.h>
/* Called with interrupts masked. Only a display at the queue front can flip. */
void ship_frame_try_flip(ShipFrame *frame);


#ifdef SHIP_PSX
#define SHIP_FRAME_WAIT_FIELD() VSync(0)
#else
/* Native blocking waits service the next field deadline explicitly. */
#define SHIP_FRAME_WAIT_FIELD() ship_psyz_advance_to(ship_psyz_clock()->next_field)
#endif

static inline void ship_frame_start(ShipFrame *frame,ShipFrameCommand *command)
{
    if(command->kind==-2)LoadImage(command->rectangle,command->pixels);
    else if(command->kind!=-1){
        assert(command->kind>=0 && command->kind<frame->count);
        DrawOTag(command->draw);
    }
}
#endif
