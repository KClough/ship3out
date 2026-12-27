#ifndef WIPE_PSX_LAYOUT_H
#define WIPE_PSX_LAYOUT_H

#include <stdint.h>

/* MIPS o32 byte offsets, emitted only in the companion ELF. Change the
 * section version if the meaning or order of these fields changes. */
#define PSX_LAYOUT_SECTION ".psx_layout.v1"
typedef struct {
    uint32_t game_size, host_size;
    uint32_t quit, random, playback, clock; /* ShipGame */
    uint32_t ports, screen;                 /* ShipGameHost */
} PsxLayout;

#endif
