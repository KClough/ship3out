/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACER_FEEDBACK_H
#define SHIP_GAME_RACER_FEEDBACK_H
#include <stdint.h>

/* Native owner of the six scalar words at retail Racer +0x34. No guest
 * stride or byte-buffer type punning: requests preserve the other lane. */
typedef struct {
    int32_t enabled;
    int32_t request_value, request_priority;
    int32_t effect_value, effect_priority, effect_payload;
} ShipRacerFeedback;
/* 80134c60: enabled=1 and the two request lanes cleared. */
void ship_racer_feedback_reset(ShipRacerFeedback *);
/* 80134c80: a different enabled value clears both lanes and stores it; an
 * equal value changes nothing. */
void ship_racer_feedback_configure(ShipRacerFeedback *, int32_t enabled);
/* 80134cb0 / 80134ce8: both signed thresholds must pass, including equality.
 * These update pending game requests; they do not execute device output. */
void ship_racer_feedback_request(ShipRacerFeedback *, int32_t value, int32_t priority);
void ship_racer_feedback_effect(ShipRacerFeedback *, int32_t value, int32_t priority,
                                int32_t payload);
/* 80134d24: advance six-word rumble state; publish two bytes if a device is bound. */
void ship_rumble_state_step(ShipRacerFeedback *state, int32_t slot, uint8_t pairs[16]);
#endif
