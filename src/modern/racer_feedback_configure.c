/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_feedback.h"

void ship_racer_feedback_configure(ShipRacerFeedback *feedback, int32_t enabled)
{
    if (feedback->enabled == enabled)
        return;
    feedback->request_value = 0;
    feedback->request_priority = 0;
    feedback->effect_value = 0;
    feedback->effect_priority = 0;
    feedback->effect_payload = 0;
    feedback->enabled = enabled;
}
