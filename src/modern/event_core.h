#ifndef SHIP_MODERN_EVENT_CORE_H
#define SHIP_MODERN_EVENT_CORE_H

#include <stdint.h>
#include <psyz/types.h>
#include "transform_ops.h"

/* 800e7264: decode one opcode and four little-endian words. buf[index] is the opcode;
 * the payload starts at buf + signed16(index + 1), including the 32767 wrap.
 * The caller supplies valid backing storage for both signed offsets and all
 * sixteen payload bytes, plus an aligned four-word output. Byte-aligned input
 * and input/output overlap are supported: each word is read before its store,
 * so a store may affect a later payload word. The opcode is read first. */
uint32_t ship_event_operation(const uint8_t *stream, int16_t index, uint32_t words[4]);

#endif
