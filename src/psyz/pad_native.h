#ifndef SHIP_PSYZ_PAD_NATIVE_H
#define SHIP_PSYZ_PAD_NATIVE_H
#include <stdbool.h>
#include <stdint.h>

/* Encode one PSX transfer, including the shorter digital report. */
static inline void ship_psyz_pad_encode(uint8_t data[8], bool present, uint16_t held, uint32_t axes)
{
    data[0] = present ? 0 : 0xff;
    data[1] = !present ? 0 : axes ? 0x73 : 0x41;
    if (!present) return;
    const uint16_t released = held ^ UINT16_MAX;
    data[2] = (uint8_t)released;
    data[3] = (uint8_t)(released >> 8);
    /* A digital pad's transfer ends after its buttons; the rest stays as it was. */
    if (axes)
        for (unsigned i = 0; i < 4; i++) data[4 + i] = (uint8_t)(axes >> (i * 8));
}

/* Host samples become visible at the next native PAL field. */
void ship_psyz_pad_input(unsigned port, bool connected, uint16_t held, uint32_t axes, uint16_t airbrakes, bool rumble);
#ifdef SHIP_PSX
/* Only the host can inject separate analogue shoulder axes. */
#define ship_psyz_pad_airbrakes(port) 0
#else
uint16_t ship_psyz_pad_airbrakes(unsigned port);
#endif
uint16_t ship_psyz_pad_motors(unsigned port); /* low byte small motor, high byte large */
/* Live menus may read the host sample without waiting for the retail poll. */
bool ship_psyz_pad_snapshot(unsigned port, uint8_t data[8]);
void Psyz_PadField(void);
#endif
