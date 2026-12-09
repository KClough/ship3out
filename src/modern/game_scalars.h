/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_GAME_SCALARS_H
#define SHIP_MODERN_GAME_SCALARS_H
#include <stdbool.h>
#include <stdint.h>
#include <libcd.h>
#include <libgte.h>
/* 801225d0: 32-bit byte swap. */
uint32_t ship_byte_swap32(uint32_t value);
/* 8012e324: reverses four bytes in place. */
void ship_byte_reverse4(uint8_t bytes[4]);
/* 8015b5fc: byte size of a variable record from its low tag byte: 1/3 12,
 * 5 20, 6 28, 2/4/7 24, 8 36, any other 0. */
uint32_t ship_record_size(uint32_t tag);
/* 80112af4: frame + frame_time (wrapped) as BCD minute/second/sector at 75
 * sectors per second, track 1. */
void ship_cd_frame_location(uint32_t frame, int32_t frame_time, CdlLOC *location);
/* 80117f2c: in place, '<' '>' '~' '#' become glyph codes 4..7 up to NUL. */
void ship_text_map_symbols(uint8_t *text);
/* 80102610: skips to the first digit (one must exist), takes at most five
 * digits, drops leading zeros but keeps the last digit, and converts with
 * BIOS atoi. */
int32_t ship_text_parse_number(const uint8_t *text);
/* 80135dd8: stores the translation of a MATRIX. */
void ship_matrix_set_translation(MATRIX *matrix, int32_t x, int32_t y, int32_t z);
/* 80135de8: retail Euler XYZ rotation, writes only the nine matrix halfwords. */
void ship_matrix_euler(MATRIX *matrix, int16_t x, int16_t y, int16_t z);
/* 8012e310: swaps two bytes in place. */
void ship_byte_swap16(uint8_t bytes[2]);
/* 80112acc: stores six words in order. */
void ship_words6_set(uint32_t destination[6], uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3,
                     uint32_t w4, uint32_t w5);
/* 801025bc: flag (DAT_801973a4) = 1 for modes 13 and 14, else 0. */
void ship_mode_alternate_set(uint8_t *flag, int32_t mode);
/* 80115ab8: stores value (menu_state_930); true when value <= 0x7a11f. */
bool ship_menu_value_set(uint32_t *state, uint32_t value);
/* 80120c24: pair (slot & 7) of the 8-pair table (DAT_801d59d8) = on, level,
 * each truncated to a byte. */
void ship_sound_pair_set(uint8_t pairs[16], int32_t slot, int32_t on, int32_t level);
#endif
