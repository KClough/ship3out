/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RECORDING_SAVE_H
#define SHIP_MODERN_RECORDING_SAVE_H
#include "racer.h"
#include "ship.h"
#include <stdint.h>

typedef struct {
    Racer *racers;
    const Ship *ships;
    int32_t *selected;       /* live 8019be44 owner, reread after each copy */
    uint8_t *result_pending; /* live movie byte 5, 80175785 */
} ShipRecordingSave;
/* 801028c4: marks movie byte 5, stores the first selected ship's total clock,
 * copies its typed local Recording into remote while retaining the old remote
 * bit-stream destination, copies 0x3000 stream bytes, then clears the final
 * selected remote's stopped halfword. No native byte-offset Racer copy.
 * Reached indices must be 0..14; streams must back the full copy and obey
 * memcpy's nonoverlap contract. Live selection and stream aliases retain the
 * original read/write ordering. Unused setup input is omitted. */
void ship_recording_save(const ShipRecordingSave *);
#endif
