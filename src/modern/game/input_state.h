#ifndef INPUT_STATE_H
#define INPUT_STATE_H

#include <psyz/types.h>

typedef struct PadData PadData;
struct PadData {
    u16 status_and_type; /* 98%: Raw pad status/type, before the button word. */
    u16 buttons;
    s8 analog_0; /* 98%: NeGcon twist; mappings can select axes by index. */
    s8 analog_1; /* 98%: Second raw analog byte, selected by some mappings. */
    s8 analog_2; /* 98%: Analog steering; mappings can select axes by index. */
    s8 analog_3; /* 98%: Analog pitch; mappings can select axes by index. */
};

/* Racer bytes 0x0c..0x1b: control flags decoded from the pad. kind is 0 for
 * no usable pad, 1 digital, 2 NeGcon, 3 analog. */
typedef struct ControlState ControlState;
struct ControlState {
    u32 flags;
    u32 pressed_flags;
    u32 previous_flags;
    u8 kind;
    u8 throttle_axis;
    u8 steer_axis;
    u8 pitch_axis;
};

#endif
