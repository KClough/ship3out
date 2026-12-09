/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

int32_t ship_recording_buttons(const Racer *racer, uint16_t speed_scale)
{
    static const uint16_t flag[10] = {0x10, 0x20, 0x40, 0x80, 0x200, 0x400, 0x800, 0x2000, 0x4000, 0x8000};
    uint32_t active = racer->flags_0c & ~racer->recording_suppressed_actions;
    int32_t buttons = (int32_t)(speed_scale & 0x1f) << 10;
    for (unsigned i = 0; i < 10; ++i)
        if (active & flag[i]) buttons |= 1 << i;
    return buttons;
}
