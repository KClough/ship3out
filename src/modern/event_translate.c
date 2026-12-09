/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_translate.h"
#include "object_header.h"

#include <limits.h>
#include <stdbool.h>

ShipEventTranslateResult ship_event_translate(EventScript *script,
                                               const uint32_t record[4],
                                               int32_t elapsed,
                                               uint8_t mirrored)
{
    const uint32_t divisor = record[0];
    /* Both retail X branches execute BREAK 7 before reading base or object:
     * 800e8b58 (mirrored), 800e8bb4 (ordinary). */
    if (divisor == 0) return SHIP_EVENT_TRANSLATE_DIVISOR_ZERO;

    int32_t translation[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        const uint32_t velocity = record[axis + 1];
        const bool negative = (velocity & UINT32_C(0x80000000)) != 0;
        /* NEGU, MULT/MFLO, DIVU and ADDU/SUBU, including INT32_MIN's
         * wrapped magnitude and negative elapsed interpreted modulo 2^32. */
        const uint32_t magnitude = negative ? UINT32_C(0) - velocity : velocity;
        const uint32_t product = magnitude * (uint32_t)elapsed;
        const uint32_t delta = product / divisor;
        const bool subtract = axis == 0 && mirrored != 0
                            ? velocity != 0 && !negative : negative;
        const uint32_t base = (uint32_t)script->base.t[axis];
        const uint32_t result = subtract ? base - delta : base + delta;
        /* Express the signed interpretation without an out-of-range cast. */
        translation[axis] = result <= INT32_MAX ? (int32_t)result
                         : -1 - (int32_t)(UINT32_MAX - result);
    }
    ObjectHeader *object = script->obj;
    TransformObject *transform = object->transform;
    transform->local_tx = translation[0];
    transform->local_ty = translation[1];
    transform->local_tz = translation[2];
    return SHIP_EVENT_TRANSLATE_OK;
}
