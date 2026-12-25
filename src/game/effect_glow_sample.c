/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects_internal.h"

#ifndef SHIP_DS3D
/* Count only complete pixel pairs, even for an odd-sized box. */
static int32_t glow_volume(int32_t *brightness, const uint32_t *pixels, int32_t total, uint32_t mask)
{
    int32_t lit = 0;
    for (int32_t i = 0; i < (total >> 1); ++i) {
        lit += (pixels[i] & mask) == mask;
        lit += (pixels[i] >> 16 & mask) == mask;
    }
    const int32_t count = lit * 0xff / total;
    int32_t value = (int32_t)((uint32_t)count +
        (uint32_t)((int32_t)((uint32_t)*brightness - (uint32_t)count) >> 1));
    *brightness = value < 0 ? 0 : value;
    value = (int32_t)((uint32_t)*brightness << 3);
    return value < 0 ? 0 : value > 255 ? 255 : value;
}
#endif

int32_t ship_effect_glow_sample(RacerTrailState *state, uint16_t mask, int32_t clock,
                                uint32_t pixels[SHIP_GLOW_WORDS], RECT *read)
{
    *read = (RECT){0};
    if ((uint32_t)clock - (uint32_t)state->glow_box_clock > 1)
        return 0;
    /* A larger box can count the tail left by an older, wider transfer.
     * The readback bank is shared by the racers and is never cleared here. */
    const int32_t total = state->glow_box_width * state->glow_box_height;
    if (total > SHIP_GLOW_MAX_PIXELS || total == 0 || !mask)
        return 0;
#ifdef SHIP_DS3D
    /* DS draws to its display engine, not the StoreImage texture backing.
     * Use the last projected nozzle's visibility instead. */
    (void)pixels;
    return state->glow_brightness;
#else
    const int32_t volume = glow_volume(&state->glow_brightness, pixels, total, mask);
    /* Publish the request before StoreImage can clamp the caller's RECT.
     * A queued transfer instead clamps its private copy. */
    *read = (RECT){state->glow_box_x, state->glow_box_y, state->glow_box_width, state->glow_box_height};
    RECT rect = *read;
    StoreImage(&rect, pixels);
    state->glow_box_width = rect.w;
    state->glow_box_height = rect.h;
    return volume;
#endif
}
