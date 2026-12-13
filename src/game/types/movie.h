#ifndef MOVIE_H
#define MOVIE_H

#include <libgpu.h>

/* MDEC movie playback state, allocated by FUN_80118588 from the three
 * DAT_801d38b8 work buffers. */
typedef struct MovieState {
    s32 vlc_size[2];       /* 0x00: words per VLC buffer */
    u_long *vlc_buf[2];    /* 0x08 */
    s32 vlc_id;            /* 0x10 */
    u_long *img_buf[2];    /* 0x14: decoded slice buffers */
    s32 img_id;            /* 0x1C */
    RECT buffers[2];       /* 0x20: frame position in each display buffer */
    s32 index;             /* 0x30: display buffer being drawn */
    s16 current_x;         /* 0x34: slice rectangle */
    s16 current_y;
    s16 slice_w;
    s16 slice_h;
    s32 busy;              /* 0x3C */
    s32 scaled;            /* 0x40: 24-bit color */
    s32 first_column;
    s32 state;             /* 0x48: 0 playing, >0 finished, 2 faded out */
    s16 offset_x;          /* 0x4C */
    s16 offset_y;          /* 0x4E */
    DISPENV *environments; /* 0x50 */
    u_long *ring;          /* 0x54 */
    s32 frame;             /* 0x58 */
    s32 start;             /* 0x5C: first sector */
    s32 end;               /* 0x60: last sector */
    s32 rate;              /* 0x64 */
    s32 fade_frames;       /* 0x68 */
} MovieState;

#endif
