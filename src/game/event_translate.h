#ifndef SHIP_EVENT_TRANSLATE_H
#define SHIP_EVENT_TRANSLATE_H

#include <stdint.h>
#include "event_script.h"

typedef enum {
    SHIP_EVENT_TRANSLATE_OK = 0,
    SHIP_EVENT_TRANSLATE_DIVISOR_ZERO
} ShipEventTranslateResult;

/* Translate the ObjectHeader/TransformObject reached through script->obj.
 * All pointers must denote valid, suitably aligned native objects; record is
 * four decoded host-order words, not an asset byte stream. Inputs may alias
 * existing compatible scalar arrays (for example script->last). All inputs
 * are consumed before the three translation stores; other state is unchanged.
 * Any nonzero mirrored value reverses X only, not Y or Z.
 *
 * Retail executes BREAK 7 on a zero divisor before reaching the setter. G
 * instead returns DIVISOR_ZERO without mutating any object. Valid script and
 * record pointers are still required; no transform/object is accessed on that
 * error. No clamping, division substitute or successful result is invented.
 */
ShipEventTranslateResult ship_event_translate(EventScript *script,
                                               const uint32_t record[4],
                                               int32_t elapsed,
                                               uint8_t mirrored);

#endif
