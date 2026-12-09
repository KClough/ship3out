#ifndef WIPE_PAL_H
#define WIPE_PAL_H

/* Retail clock constants.
 * PAL is 3406 x 314 video ticks, rescaled to the 33.8688 MHz clock. */
#define PSX_CPU_HZ     33868800u
#define PSX_FRAME_NTSC 564480u
#define PSX_FRAME_PAL  680823u
#define PSX_FRAME_PAL_NUM 482961862656ull
#define PSX_FRAME_PAL_DEN 709379ull

#endif
