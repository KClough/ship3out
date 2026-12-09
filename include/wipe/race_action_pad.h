#ifndef WIPE_RACE_ACTION_PAD_H
#define WIPE_RACE_ACTION_PAD_H

#include "wipe/link.h"
#include "wipe/pad.h"

/* The worker's canonical pad bit for each host race action. */
static const uint16_t race_action_pad[RACE_ACTIONS] = {
    PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_START, PAD_CROSS, PAD_CIRCLE,
    PAD_TRIANGLE, PAD_SQUARE, PAD_L2, PAD_R2, PAD_R1, PAD_L1,
};

#endif
