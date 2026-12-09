#ifndef SHIP_MODERN_EVENT_REROUTE_H
#define SHIP_MODERN_EVENT_REROUTE_H

#include <stdint.h>

#include "texture_store.h"
#include "variable_records.h"

/* Retail page rerouting for one variable-record list.
 *
 * list->records is a byte stream of fixed-width little-endian scalar records;
 * list->count is signed16. Only types 1..8 are supported, with the retail
 * strides 12, 24, 12, 24, 20, 28, 24 and 36. Any other type aborts the call:
 * this interface has no diagnostic/error fallback for malformed input.
 *
 * texture_base is added to source/destination as unsigned16 and the result is
 * interpreted as signed16, exactly like the retail index add. source or
 * destination equal to 0x04d2 is the retail INDEX_NONE sentinel and disables
 * that side before the base addition; the table is not read for it.
 *
 * Every table slot the call can reach must exist in a non-NULL texture table:
 * wrapped source/destination indices when not sentinel, current_a/current_b
 * when not -1, and the sign-extended type-8 record index when its current-*
 * branch runs. Each reachable slot must hold a valid QuadTextureResource.
 * Resource headers are written in retail order (source, destination,
 * current_a, current_b), so aliased table entries keep the last write. Record
 * pages are copied from those final headers, not from pre-alias values.
 *
 * The list, its table and its record area are otherwise unchanged. Permitted
 * record writes are the 16-bit page at +6 for types 2, 4 and 8, and the page at
 * +2 for type 6. Resource headers only change unknown_02. There is no
 * allocation, guest mapping, or global state. */
void ship_event_reroute(VariableRecordList *list, const ShipTextureStore *textures,
                        uint16_t texture_base, int16_t source, int16_t destination,
                        int16_t display_page, uint8_t track_kind);

#endif
