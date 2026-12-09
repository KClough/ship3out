#ifndef SHIP_MODERN_EVENT_ORIENT_H
#define SHIP_MODERN_EVENT_ORIENT_H

#include <libgte.h>
#include <stdint.h>

#include "event_script.h"
#include "gte_native.h"

typedef enum {
    SHIP_EVENT_ORIENT_OK = 0,
    SHIP_EVENT_ORIENT_DIVISOR_ZERO
} ShipEventOrientResult;

/* Native replacement for FUN_80135030: compose Z * (Y * X) with the retail
 * GTE operation order and write only `out`'s nine rotation halfwords.  Angles
 * are genuine signed halfwords; translation and other output fields are untouched.
 * GTE registers retain the actual command effects.
 * `out` must point at a native writable MATRIX. */
void ship_event_rotate(Gte *gte, MATRIX *out, int16_t rx, int16_t ry, int16_t rz);

/* Native replacement for FUN_800e88a0.
 *
 * `record` contains the event action's four decoded host-order words, matching
 * the numeric u32 values the original reads: record[0] is the unsigned span,
 * and the three following words are signed rotation deltas.  `elapsed` keeps
 * the original signed parameter but participates in unsigned multiply/divide
 * exactly as the R3000 code does. Retail executes BREAK 7 for a zero span;
 * native code returns DIVISOR_ZERO without changing script/object/transform
 * or GTE state. Only record[0] is read on this error path.
 *
 * `mirrored` is the explicit value of the original's event_script_flags test:
 * any nonzero value negates the Y and Z angles.  The function writes only the
 * nine rotation halfwords of script->matrix[1] and of
 * script->obj->transform; it does not change either translation, script->base,
 * or any other script/object state.
 *
 * `script->obj` must point at a native ObjectHeader whose transform is
 * non-null.  Both matrices are native scalar structures, not serialized guest
 * addresses. */
ShipEventOrientResult ship_event_orient(Gte *gte, EventScript *script, const uint32_t record[4],
                       int32_t elapsed, uint8_t mirrored);

#endif
