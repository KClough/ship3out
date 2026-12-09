/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_feedback.h"
void ship_racer_feedback_reset(ShipRacerFeedback *record)
{
    record->enabled = 1;
    record->request_value = 0;
    record->request_priority = 0;
    record->effect_value = 0;
    record->effect_priority = 0;
    record->effect_payload = 0;
}
