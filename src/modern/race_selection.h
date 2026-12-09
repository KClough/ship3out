/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACE_SELECTION_H
#define SHIP_MODERN_RACE_SELECTION_H
#include <stdbool.h>
#include <stdint.h>
/* 801025e4: track ids 16, 19 and 22 (setup[5] / DAT_801d1b7c[5]). */
bool ship_track_alternate(int32_t id);
/* 80115a28 (DAT_8019be44): mode is DAT_8018f08c, flag DAT_80173ac0. 9 for
 * mode 2 or flag 0, otherwise 8 for nonzero mode and 9 for mode 0. */
int32_t ship_racer_primary(uint8_t mode, int16_t flag);
/* 80115a68 (DAT_8018ae98): gate is DAT_8018ae94. -1 for gate 0, 10 for flag
 * 0, otherwise 10 for mode 0 and 11 for nonzero mode. */
int32_t ship_racer_secondary(int32_t gate, int16_t flag, uint8_t mode);
#endif
