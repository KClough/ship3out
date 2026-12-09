/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"

uint32_t ship_recording_buttons_apply(Racer *racer, int32_t buttons)
{
    static const uint16_t flag[10] = {0x10, 0x20, 0x40, 0x80, 0x200, 0x400, 0x800, 0x2000, 0x4000, 0x8000};
    uint32_t recorded = (uint32_t)buttons & 0xffff, flags = 0;
    for (unsigned i = 0; i < 10; ++i)
        if (recorded & (1u << i)) flags |= flag[i];
    racer->flags_0c = flags;
    return recorded >> 10;
}
