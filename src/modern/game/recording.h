#ifndef RECORDING_H
#define RECORDING_H

#include <psyz/types.h>

/* Per-racer recording state; Racer holds two of these at 0x118 and 0x204. */
typedef struct {
    u32 rng_seed;
    u32 pickup_rng_state;
    s32 cursor;                 /* 0x08: bit cursor */
    s32 last_cursor;            /* 0x0c */
    u16 mode;
    s16 stopped;                /* 0x12 */
    u16 previous_button_word;
    u8 previous_pitch_axis;
    u8 previous_steer_axis;
    u8 previous_action_5_axis;
    u8 mode_slot;
    u8 track_id;
    u8 speed_class;
    u8 race_phase;
    u8 racer_count;             /* 0x1d */
    u8 clock_pad[2]; /* 90%: Two retained bytes align the serialized clock. */
    s32 clock;                  /* 0x20 */
    u8 classes[15];             /* 0x24 */
    u8 ships[15];               /* 0x33 */
    u8 modes[0x22];             /* 0x42 */
    s32 offsets[0x20];          /* 0x64 */
    u8 extra;                   /* 0xe4 */
    u8 stream_ptr_pad[3]; /* 95%: Retained bytes after the extra-axis flag, before the pointer. */
    u16 *bits;        /* 0xe8 */
} Recording;

#endif
