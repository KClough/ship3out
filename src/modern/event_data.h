/* Native event data; original game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_EVENT_DATA_H
#define SHIP_MODERN_EVENT_DATA_H
#include <stdint.h>

extern uint8_t event_updates_active; /* Retail: DAT_801732b1. */
extern int32_t event_script_timer;
extern const uint16_t event_opcode_strides[14];
/* RGB consumers see explicit retail little-endian bytes, not host u32 words. */
extern const uint8_t animation_recolour_palette_one[32];
extern const uint8_t animation_recolour_palette_two[36];
#endif
