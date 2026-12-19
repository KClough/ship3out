/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_EFFECT_PROJECTION_H
#define SHIP_EFFECT_PROJECTION_H
#include "effects.h"
#include "gte_native.h"

/* Returns the first axis out of 16-bit range, or 3 once projected. */
static inline unsigned ship_effect_rtps(Gte *gte, const uint32_t offset[3], const uint32_t position[3])
{
    int32_t v[3];
    for (unsigned i = 0; i < 3; ++i) {
        v[i] = (int32_t)(position[i] + offset[i]);
        if ((uint32_t)((v[i] >> 15) + 1) >= 2) return i;
    }
    ship_gte_vector(gte, 0, v[0], v[1], v[2]);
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
