/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_feedback.h"
void ship_racer_feedback_effect(ShipRacerFeedback *record, int32_t value, int32_t priority,
                                int32_t payload)
{
    if (priority >= record->effect_priority && value >= record->effect_value) {
        record->effect_value = value;
        record->effect_priority = priority;
        record->effect_payload = payload;
    }
}
