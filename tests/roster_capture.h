#ifndef TEST_ROSTER_CAPTURE_H
#define TEST_ROSTER_CAPTURE_H

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "roster_entry.h"
#include "wipe/semantic_pools.h"

enum { ROSTER_WIRE_BYTES = 0x98 };

/* Read the live fields from a randomized retail fixture without treating
 * the fixture bytes as the native object representation. */
static inline void roster_fixture_read(RosterEntry *entry, const uint8_t wire[ROSTER_WIRE_BYTES])
{
    uint8_t *native_bytes = (uint8_t *)entry;
#define ROSTER_BYTES_U8 1
#define ROSTER_BYTES_S16 2
#define ROSTER_BYTES_S32 4
#define COPY(F, owner, id, name, guest, member, off, type, count, ...) \
    memcpy(native_bytes + offsetof(RosterEntry, member), wire + (off), ROSTER_BYTES_##type * (count));
    SEM_ROSTER_FIELDS(_, COPY)
#undef COPY
#undef ROSTER_BYTES_U8
#undef ROSTER_BYTES_S16
#undef ROSTER_BYTES_S32
    entry->configured_grid_size = wire[0x86];
    entry->checkpoints_enabled = wire[0x87];
    entry->p1_rumble_enabled = wire[0x88];
    entry->p2_rumble_enabled = wire[0x89];
    entry->track_group = (int8_t)wire[0x8a];
}

/* Native test fixtures still emit the frozen retail layout. Only the
 * retained bytes come from the compact native roster. */
static inline void roster_capture(uint8_t *wire, const RosterEntry *entry)
{
    const uint8_t *native_bytes = (const uint8_t *)entry;
#define ROSTER_BYTES_U8 1
#define ROSTER_BYTES_S16 2
#define ROSTER_BYTES_S32 4
#define COPY(F, owner, id, name, guest, member, off, type, count, ...) \
    memcpy(wire + (off), native_bytes + offsetof(RosterEntry, member), ROSTER_BYTES_##type * (count));
    SEM_ROSTER_FIELDS(_, COPY)
#undef COPY
#undef ROSTER_BYTES_U8
#undef ROSTER_BYTES_S16
#undef ROSTER_BYTES_S32
    wire[0x86] = entry->configured_grid_size;
    wire[0x87] = entry->checkpoints_enabled;
    wire[0x88] = entry->p1_rumble_enabled;
    wire[0x89] = entry->p2_rumble_enabled;
    wire[0x8a] = (uint8_t)entry->track_group;
}

static inline void roster_fixture_defaults(uint8_t *wire, bool cold)
{
    wire[0x07] = wire[0x09] = wire[0x0a] = wire[0x0b] = wire[0x26] = 0;
    wire[0x0d] = wire[0x1c] = 1;
    if (cold) {
        wire[0x0e] = 150;
        wire[0x0f] = 0;
    }
    memset(wire + 0x54, 0, 9);
    wire[0x58] = 1;
    memset(wire + 0x60, 0, 14);
    memset(wire + 0x6f, 0, 16);
}

static inline void roster_fixture_write(FILE *out, const RosterEntry *entry,
                                        uint8_t fill, bool defaults, bool cold)
{
    uint8_t wire[ROSTER_WIRE_BYTES];
    memset(wire, fill, sizeof wire);
    if (defaults) roster_fixture_defaults(wire, cold);
    roster_capture(wire, entry);
    assert(fwrite(wire, sizeof wire, 1, out) == 1);
}

#endif
