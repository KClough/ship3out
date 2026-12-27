#ifndef SHIP_HOST_INPUT_STAGE_H
#define SHIP_HOST_INPUT_STAGE_H

#include "../host_input.h"

void gamepad_rumble(HostGamepad *pad, uint16_t motors, uint64_t now);
void gamepad_adaptive_airbrakes(HostGamepad *pad, unsigned mode, unsigned triggers);
bool keyboards_distinct(void);
bool menu_has_back(const LinkFrame *frame);

#endif
