/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_SHIP_NEIGHBOR_H
#define SHIP_MODERN_SHIP_NEIGHBOR_H
#include "ship.h"
#include "ship_scan.h"
#include <stdint.h>
/* 800e5250 (excluded 0x8000) and 800e5358 (excluded 0x18000): self narrows
 * to signed16; search backward at most fifteen entries, wrapping at count,
 * ignoring ships with any excluded flags_ec bit and self. A missing self
 * starts at the last row. All reached list rows/ship indices have actual
 * backing, including any signed index; no guest byte-stride arithmetic.
 * Inputs and GTE are untouched. */
int32_t ship_neighbor(const Ship *, const ShipListEntry *, int16_t count,
                      int32_t self, uint32_t excluded);
int32_t ship_neighbor_active(const Ship *, const ShipListEntry *, int16_t count, int32_t self);
/* 800e5144: forward counterpart with flag 0x8000. Self's row (or count when
 * absent; row 0 when count<=0) starts fifteen forward steps. The position
 * narrows to signed16 and wraps to row 0 when not below count, while the row
 * cursor only increments or resets, as in retail. Reached rows/ships have
 * backing. Inputs and GTE are untouched. */
int32_t ship_neighbor_forward(const Ship *, const ShipListEntry *, int16_t count, int32_t self);
#endif
