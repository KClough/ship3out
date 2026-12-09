/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RANDOM_RECORDS_H
#define SHIP_MODERN_RANDOM_RECORDS_H
#include <stdint.h>
#include "object_header.h"
/* 80138078: one ship_effect_random draw (retail 80173a94, cosmetic_random) mapped to
 * -128..126 as draw % 255 - 128. */
int32_t ship_random_signed(uint32_t *state);
/* A bird's 16-byte record (RandRecord in the decomp). Retail keeps
 * the bird's model (800fc048/800fab34) in the first word; the draw hooks
 * read that word and the seed as a SceneNodeEntry's node and frame index. */
typedef struct ShipBirdRecord {
    ObjectHeader *model; /* retail value word */
    uint8_t mode;
    int8_t untouched;
    int16_t seed; /* wing frame 0..a, animated by 800fc688 */
    int16_t a;
    int16_t b;
    int16_t c;
    uint16_t tail; /* the allocation's last halfword; never written */
} ShipBirdRecord;
/* 800fc63c / 800fc760: enabled (mode 0) and disabled (mode 1) bird record
 * reset: model stored, seed = one draw & 0x1f, a/b/c = 31/2/1. The byte after
 * mode is untouched. */
void ship_bird_record_reset(ShipBirdRecord *record, ObjectHeader *model, uint32_t *state);
void ship_bird_record_reset_disabled(ShipBirdRecord *record, ObjectHeader *model, uint32_t *state);
#endif
