/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_DROID_STATE_H
#define SHIP_MODERN_DROID_STATE_H
#include <libgte.h>
#include "track.h"

/* Native owner of the rescue droid at retail Racer +0x2f0 (the Chaser view).
 * Field names give retail offsets relative to +0x2f0. */
typedef struct ShipDroid {
    Section *section;           /* +0x00 */
    u16 unknown_04;
    VECTOR pos;                 /* +0x08 */
    s32 vel[3];                 /* +0x18 */
    u8 velocity_pad[4]; /* 92%: Fourth word of the velocity slot; motion reads XYZ. */
    s32 push[3];                /* +0x28 */
    u8 push_pad[4]; /* 92%: Fourth word of the steering-push slot; motion reads XYZ. */
    s16 yaw, pitch, roll, turn; /* +0x38 */
    u16 unknown_40, unknown_42;
    s16 timer;                  /* +0x44 */
    void (*handler)();          /* +0x48: identity, dispatched by the caller */
    u8 state;                   /* +0x4c: 2 riding, 3 returning */
    s16 height;                 /* +0x4e */
} ShipDroid;
#endif
