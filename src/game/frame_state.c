#include "frame.h"
ShipFrame *ship_frame_current;
ShipFrame *ship_frame_bind(ShipFrame *frame)
{
    ShipFrame *previous=ship_frame_current;
    ship_frame_current=frame;
    return previous;
}
