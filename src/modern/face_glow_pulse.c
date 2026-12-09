/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "race_rules.h"

void ship_face_glow_pulse(TrackFace *const faces[128], int32_t count,
                          int32_t *level, int32_t *step)
{
    if (count > 128) abort(); /* retail reads past 801d713c */
    const uint32_t value = (uint32_t)*level;
    const uint8_t rgb[3] = {(uint8_t)((int32_t)(value * 0x10u) >> 8),
                            (uint8_t)((int32_t)(value * 0x60u) >> 8),
                            (uint8_t)((int32_t)(value * 0xc0u) >> 8)};
    for (int32_t i = 0; i < count; ++i)
        for (unsigned c = 0; c < 3; ++c)
            faces[i]->tint_bytes[c] = faces[i]->tint_bytes[4 + c] = rgb[c];
    *level = (int32_t)(value + (uint32_t)*step);
    if (*level >= 0x100) {
        *level = 0xff;
        *step = (int32_t)(0u - (uint32_t)*step);
    }
    if (*level < 0x60) {
        *level = 0x60;
        *step = (int32_t)(0u - (uint32_t)*step);
    }
}
