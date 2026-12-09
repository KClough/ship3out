/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_rules.h"

int32_t ship_event_clock(ShipEventClock *clock, uint8_t *started, ShipControllerPoll *poll,
                         ShipFrame *frame, bool hold, int32_t speed_scale)
{
    if (*started == 0) {
        clock->elapsed = 0;
        clock->previous = 0;
        *started = 1;
    }
    clock->sample = ship_controller_clock(poll, frame);
    const int advanced = clock->previous != 0 && !hold && clock->elapsed >= 0;
    if (advanced) {
        clock->step = (int32_t)((uint32_t)speed_scale << 1);
        clock->elapsed = (int32_t)((uint32_t)clock->elapsed + (uint32_t)speed_scale * 20u);
    }
    clock->previous = clock->sample;
    return clock->elapsed;
}
