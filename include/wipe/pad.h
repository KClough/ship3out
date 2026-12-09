/* The controller: the buffers PadInitDirect registered, refilled at each
 * vertical blank the way a digital pad would answer. */
#ifndef WIPE_PAD_H
#define WIPE_PAD_H

#include <stdint.h>

/* Bit order is the controller's own: byte one of the transfer holds
 * SELECT..LEFT, byte two L2..SQUARE, and both arrive active low. */
#define PAD_SELECT   0x0001u
#define PAD_L3       0x0002u
#define PAD_R3       0x0004u
#define PAD_START    0x0008u
#define PAD_UP       0x0010u
#define PAD_RIGHT    0x0020u
#define PAD_DOWN     0x0040u
#define PAD_LEFT     0x0080u
#define PAD_L2       0x0100u
#define PAD_R2       0x0200u
#define PAD_L1       0x0400u
#define PAD_R1       0x0800u
#define PAD_TRIANGLE 0x1000u
#define PAD_CIRCLE   0x2000u
#define PAD_CROSS    0x4000u
#define PAD_SQUARE   0x8000u

/* Which buttons are held on `port` (0 or 1), as a set bit per PAD_* above. */
void pad_set(int port, uint16_t held);
uint16_t pad_get(int port);

#endif
