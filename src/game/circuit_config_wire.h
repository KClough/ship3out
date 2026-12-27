/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_CIRCUIT_CONFIG_WIRE_H
#define SHIP_GAME_CIRCUIT_CONFIG_WIRE_H

#include <stddef.h>
#include <stdint.h>

enum {
    CIRCUIT_ROUTE_COUNT = 32,
    CIRCUIT_ROUTE_MODE_COUNT = (0xcb0 - 0x66e) / 2,
    CIRCUIT_ENTRY_COUNT = 128,
    CIRCUIT_ENTRY_WIRE_BYTES = 0xe8,
};

/* Routes and camera data start together at +0x60. All values are little-endian. */
typedef struct {
    uint8_t route_number[2][4];
    uint8_t mode[4];
    uint8_t retail_section[2][4];
    uint8_t entry_number[2][4];
    uint8_t param_a[4];
    uint8_t param_b[4];
    uint8_t duration[4];
    uint8_t limit[4];
    uint8_t unknown_2c[4];
} CircuitRouteWire;

typedef struct {
    uint8_t route_camera_gate[4];
    uint8_t selected_view_index[4];
    uint8_t entry_b_mode[4];
    uint8_t unknown_0c[0x18];
    uint8_t fixup_word_index[4];
    uint8_t unknown_28[0x28];
    uint8_t retail_entry_index[4];
    uint8_t retail_entry[4];
    uint8_t unknown_58[8];
    CircuitRouteWire routes[CIRCUIT_ROUTE_COUNT];
    uint8_t unknown_660[4];
    uint8_t retail_start_section[4];
    uint8_t retail_start_section_alias[4];
    uint8_t start_route[2];
    uint8_t route_mode[CIRCUIT_ROUTE_MODE_COUNT][2];
} CircuitConfigWire;

_Static_assert(sizeof(CircuitRouteWire) == 0x30 &&
               offsetof(CircuitRouteWire, mode) == 0x08 &&
               offsetof(CircuitRouteWire, retail_section) == 0x0c &&
               offsetof(CircuitRouteWire, entry_number) == 0x14 &&
               offsetof(CircuitRouteWire, unknown_2c) == 0x2c, "circuit route wire layout");
_Static_assert(sizeof(CircuitConfigWire) == 0xcb0 &&
               offsetof(CircuitConfigWire, routes) == 0x60 &&
               offsetof(CircuitConfigWire, unknown_660) == 0x660 &&
               offsetof(CircuitConfigWire, retail_start_section) == 0x664 &&
               offsetof(CircuitConfigWire, retail_start_section_alias) == 0x668 &&
               offsetof(CircuitConfigWire, start_route) == 0x66c &&
               offsetof(CircuitConfigWire, route_mode) == 0x66e, "circuit config wire layout");

#endif
