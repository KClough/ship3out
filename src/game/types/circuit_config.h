#ifndef CIRCUIT_CONFIG_H
#define CIRCUIT_CONFIG_H

#include <psyz/types.h>
#include "track.h"
#include "circuit_config_wire.h"

/* Hosts retain the retail layout. PSX and DS keep the four runs of camera
 * fields, including the second word mirrored at wire offset 0x1c. */
typedef struct {
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    u8 unknown_00[8];
#endif
    s16 position_mode;
    s16 distance;
    s32 position_x;
    s32 position_y;
    s32 position_z;
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    u8 unknown_18[4];
#endif
    s32 unknown_1c;
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    u8 unknown_20[0x0c];
#endif
    s16 blend;
    s16 pull;
    union {
        s32 word;
        s16 half;
    } viewport_height;
    union {
        s32 word;
        s16 half;
    } viewport_width;
    s32 forward_offset;
    s32 lateral_offset;
    s32 vertical_offset;
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    u8 unknown_44[0xe0 - 0x44];
#endif
    s32 duration;
    s32 next_index;
} CircuitEntry;

#if defined(SHIP_PSX) || defined(SHIP_DS)
_Static_assert(sizeof(CircuitEntry) == 52 &&
               offsetof(CircuitEntry, unknown_1c) == 16 &&
               offsetof(CircuitEntry, blend) == 20 &&
               offsetof(CircuitEntry, duration) == 44, "compact camera entry layout");
#else
_Static_assert(sizeof(CircuitEntry) == CIRCUIT_ENTRY_WIRE_BYTES &&
               offsetof(CircuitEntry, position_x) == 0x0c &&
               offsetof(CircuitEntry, unknown_1c) == 0x1c, "retail camera entry layout");
#endif

enum { CIRCUIT_VIEW_COUNT = CIRCUIT_ROUTE_COUNT };

/* Decoded per-view camera state. The route numbers belong to the wire record. */
typedef struct {
    s32 mode;
    Section *section;
    u8 retail_second_section[4]; /* The native second pointer lives in ShipCircuitRoutes.routes. */
    s32 entry_a;
    s32 entry_b;
    s32 param_a;
    s32 param_b;
    s32 route_duration;
    s32 limit;
    u8 unknown_24[4];
} CircuitView;

typedef struct {
    s32 route_camera_gate; /* Zero disables the route camera. */
    u8 selected_view_index_bytes[4]; /* Serialized view index for the mode-2 fixup. */
    s32 entry_b_mode; /* 92%: Serialized entry-B route mode; see ShipCameraRoute. */
    s32 unknown_0c[6];
    u32 fixup_word_index; /* Fixup writes 4 at +0x0c + 4 * index. */
    s32 unknown_28[10];
    s32 *entry_index;
    CircuitEntry *entry;
    u8 unknown_58[8];
    CircuitView view[CIRCUIT_VIEW_COUNT];
    u8 route_number_bytes[CIRCUIT_VIEW_COUNT][2][4];
    u8 unknown_660[4];
    u8 retail_start_section[4];
    u8 retail_start_section_alias[4]; /* Guest pointer written alongside the slot at +0x664. */
    s16 start_route;
    /* Camera mode per Section route; the route count is not known, so the
       array runs to the end of the record. */
    s16 route_mode[CIRCUIT_ROUTE_MODE_COUNT];
} CircuitConfig;

extern CircuitConfig DAT_8017f918;
extern CircuitEntry DAT_801805cc[128];

#endif
