#ifndef SHIP_PSYZ_PAD_NATIVE_H
#define SHIP_PSYZ_PAD_NATIVE_H
#include <stdbool.h>
#include <stdint.h>

/* Host samples become visible at the next native PAL field. */
void ship_psyz_pad_input(unsigned port, bool connected, uint16_t held, uint32_t axes, uint16_t airbrakes, bool rumble);
uint16_t ship_psyz_pad_airbrakes(unsigned port);
uint16_t ship_psyz_pad_motors(unsigned port); /* low byte small motor, high byte large */
/* Live menus may read the host sample without waiting for the retail poll. */
bool ship_psyz_pad_snapshot(unsigned port, uint8_t data[8]);
void Psyz_PadField(void);
#endif
