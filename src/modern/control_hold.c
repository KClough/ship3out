/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "control_map.h"
void ship_control_hold(Racer *racer, CountdownState *countdown)
{
    uint8_t *pad = racer->pad_sample;
    uint16_t type = (uint16_t)(pad[0] | pad[1] << 8);
    if (type == 0x2300 || type == 0x4100 || type == 0x7300) {
        uint16_t pressed = (uint16_t)~(pad[2] | pad[3] << 8);
        racer->held_pad_buttons |= pressed & 0x30f8u;
        if (type == 0x2300) {
            if ((int8_t)pad[5] < 0) racer->held_pad_buttons |= 0x4000;
            if ((int8_t)pad[6] < 0) racer->held_pad_buttons |= 0x8000;
            if ((int8_t)pad[7] < 0) racer->held_pad_buttons |= 0x400;
            racer->held_pad_buttons |= pressed & 0x800u;
            racer->held_pad_kind = 2;
        } else {
            racer->held_pad_buttons |= pressed & 0xcf01u;
            racer->held_pad_kind = type == 0x7300 ? 3 : 1;
        }
    } else {
        racer->held_pad_kind = 0;
        racer->previous_pad_buttons = 0;
        racer->held_pad_buttons = 0;
        racer->pressed_pad_buttons = 0;
        pad[2] = pad[3] = 0xff;
    }
    countdown->no_pad = racer->held_pad_kind == 0;
}
