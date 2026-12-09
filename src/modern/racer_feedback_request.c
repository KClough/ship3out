/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_feedback.h"
void ship_racer_feedback_request(ShipRacerFeedback *record, int32_t value, int32_t priority)
{
    if (priority >= record->request_priority && value >= record->request_value) {
        record->request_value = value;
        record->request_priority = priority;
    }
}
