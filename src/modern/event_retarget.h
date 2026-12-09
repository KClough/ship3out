#ifndef SHIP_EVENT_RETARGET_H
#define SHIP_EVENT_RETARGET_H

#include <stdint.h>
#include "texture_store.h"

/* Re-point matching variable records from one texture resource to another.
 * The wrapped source/destination indices (texture_base plus the signed16
 * arguments, truncated and sign-extended to 16 bits) must be valid,
 * non-negative indices in textures->textures. Both resources are resolved
 * before the record walk and are never mutated.
 *
 * Records are the canonical variable-size little-endian byte records reached
 * through list->records. For each of list->count records, the first byte is a
 * supported type 1..8 with canonical strides 12,24,12,24,20,28,24,36. A
 * non-positive count performs no record writes. Types 2, 4 and 8 whose
 * little-endian index at +2 equals the wrapped source bits have six or eight
 * UV bytes at +8 shifted by the destination origin minus the source origin,
 * then palette at +4, index at +2 and page at +6 are replaced from the
 * destination resource. Other types only advance. Any other record type
 * aborts; callers must provide enough backing record storage for count.
 * Record bytes have no native alignment or endianness assumption. */
void ship_event_retarget(VariableRecordList *list, const ShipTextureStore *textures,
                         uint16_t texture_base, int16_t source, int16_t destination);

#endif
