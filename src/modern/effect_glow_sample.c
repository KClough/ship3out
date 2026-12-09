/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects_internal.h"
#include "racer_effects.h"

int32_t ship_effect_glow_sample(RacerTrailState *state, const Racer *racers, int32_t index,
                                const Racer *player, int32_t clock, uint32_t pixels[0x1000])
{
    if (state->glow_box_clock != (int32_t)((uint32_t)clock - 1u) && state->glow_box_clock != clock)
        return 0;
    const uint32_t mask = player->destroyed ? 0x4210 : 0x7fff;
    const int32_t total = state->glow_box_width * state->glow_box_height;
    if (total > 0x1000 || total == 0)
        return 0;
    int32_t value = 0;
    if (ship_racer_type_zero(racers, index)) {
        const int32_t words = total >> 1;
        int32_t lit = 0;
        for (int32_t i = 0; i < words; ++i) {
            lit += (pixels[i] & mask) == mask;
            lit += (pixels[i] >> 16 & mask) == mask;
        }
        const int32_t count = lit * 0xff / total;
        value = (int32_t)((uint32_t)count +
                          (uint32_t)((int32_t)((uint32_t)state->glow_brightness - (uint32_t)count) >> 1));
        if (value < 0)
            value = 0;
        state->glow_brightness = value;
        value = (int32_t)((uint32_t)value << 3);
        /* Retail passes the state box itself as the RECT. An idle GPU runs
         * the read at once and clamps the caller's width and height in
         * place; a queued read clamps its own copy and leaves rect as is. */
        RECT rect = {state->glow_box_x, state->glow_box_y, state->glow_box_width, state->glow_box_height};
        StoreImage(&rect, pixels);
        state->glow_box_width = rect.w;
        state->glow_box_height = rect.h;
    }
    if (value >= 0x100)
        value = 0xff;
    if (value < 0)
        value = 0;
    return value;
}
