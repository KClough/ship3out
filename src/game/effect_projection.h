/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_EFFECT_PROJECTION_H
#define SHIP_EFFECT_PROJECTION_H
#include "effects.h"
#include "gte_native.h"

/* Returns the first axis out of 16-bit range, or 3 once projected. */
static inline unsigned ship_effect_rtps(Gte *gte, const uint32_t offset[3], const uint32_t position[3])
{
#ifdef SHIP_PSX
    /* Keep the common sprite projection in registers. The size build
     * otherwise spills the XYZ array and dispatches both COP2 writes. */
    const uint32_t x = position[0] + offset[0];
    if (x + 32768u >= 65536u) return 0;
    const uint32_t y = position[1] + offset[1];
    if (y + 32768u >= 65536u) return 1;
    const uint32_t z = position[2] + offset[2];
    if (z + 32768u >= 65536u) return 2;
    ship_gte_vector(gte, 0, x, y, z);
#else
    int32_t v[3];
    for (unsigned i = 0; i < 3; ++i) {
        v[i] = (int32_t)(position[i] + offset[i]);
        if ((uint32_t)((v[i] >> 15) + 1) >= 2) return i;
    }
    ship_gte_vector(gte, 0, v[0], v[1], v[2]);
#endif
    gte_execute(gte, 0x4a180001);
    return 3;
}

/* Retail consumes a pending sparkle only when the driving view accepts
 * its line. A spectator, an additional submission or no display at all
 * must not change what the next local player sees. */
static inline void ship_effect_consume_spark(Gte *gte, const ViewObject *eye, EventRec48 *record)
{
    const uint32_t offset[] = {eye->x, eye->y, eye->z};
    if (ship_effect_rtps(gte, offset, record->data) == 3 && !(gte_read_ctrl(gte, 31) & 0x80460000u))
        record->pad_2c = 0;
}
#endif
