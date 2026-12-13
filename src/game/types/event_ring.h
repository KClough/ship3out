#ifndef EVENT_RING_H
#define EVENT_RING_H

#include <psyz/types.h>

/* 48-byte record of the 256-entry ring at DAT_801e1f14 + 4. */
typedef struct {
    u32 data[3];        /* position, advanced by h_a each update */
    u32 position_pad; /* 89%: No fourth position component in native event updates. */
    u16 h_a[3];         /* signed velocity */
    u16 gap_16;
    u16 h_b[3];         /* signed acceleration */
    u32 src_word;
    u32 word_24;        /* progress; the record ends at 4096 */
    u32 stack_arg1;     /* progress rate */
    u8 pad_2c;
    u8 id;              /* motion type */
    u8 stack_arg2;
    u8 active;
} EventRec48;

#endif
