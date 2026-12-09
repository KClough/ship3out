/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_VARIABLE_RECORD_OPS_H
#define SHIP_MODERN_VARIABLE_RECORD_OPS_H
#include <stdint.h>
#include "variable_records.h"
/* Byte shuffles that reverse the winding of serialized variable records.
 * Records are fixed-width byte arrays; no field is reinterpreted. */
/* 80112048: swaps bytes 0 and 2. */
void ship_winding_swap3(uint8_t record[3]);
/* 80112064: swaps bytes 0/1 and 2/3. */
void ship_winding_swap4(uint8_t record[4]);
/* 80112088: type 2 swaps the byte pairs at 8 and 12; type 6 those at 4 and 8;
 * other types are unchanged. */
void ship_winding_swap_uv3(uint8_t *record);
/* 80111c0c: types 4 and 8 swap the byte pairs at 8/10 and 12/14; other types
 * are unchanged. */
void ship_winding_swap_uv4(uint8_t *record);
/* 80112124: swaps the colour triples at 0x14/0x18 and 0x1c/0x20. */
void ship_winding_swap_colours4(uint8_t *record);
/* 801121a8: swaps the colour triples at 0x10 and 0x18. */
void ship_winding_swap_colours3(uint8_t *record);
/* 800e8350: walks list->count records. Types 1/3 take the colour at +8 (12
 * bytes), 5 at +8/+12/+16 (20), 7 at +8..+20 (24); 2/4 take the halved colour
 * at +20 (24), 6 at +16/+20/+24 (28), 8 at +20..+32 (36). Other types change
 * nothing and do not advance, as in retail. */
void ship_object_recolour(VariableRecordList *list, const uint8_t rgb[3]);
#endif
