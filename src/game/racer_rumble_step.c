/* Retail 80134d24 rumble state step; no native device IO. */
#include "racer_feedback.h"
#include "game_scalars.h"

void ship_rumble_state_step(ShipRacerFeedback *state, int32_t slot, uint8_t pairs[16])
{
    int32_t on = 0, level = 0;
    if (state->enabled != 0) {
        int32_t count = state->request_value;
        int32_t held = state->effect_value;
        on = count != 0;
        if (held >= 0) {
            int32_t shifted = held >> 8;
            level = shifted & 255;
            if (shifted >= 256) level = 255;
        }
    }
    if (pairs) ship_sound_pair_set(pairs,slot,on,level);
    if (state->enabled != 0) {
        if (state->request_value == 0 || --state->request_value == 0)
            state->request_priority = 0;
        state->effect_value = (int32_t)((uint32_t)state->effect_value * (uint32_t)state->effect_payload) >> 8;
        if (state->effect_value < 50) {
            state->effect_value = 0;
            state->effect_priority = 0;
        }
    }
}
