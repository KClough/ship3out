/* Native-width game heap lifecycle. The caller owns header-aligned arenas of
 * header-aligned length, each smaller than 8 MiB; size/used remain fixed-width
 * game byte counts. Initialization does not clear payload memory. */
#ifndef SHIP3OUT_MODERN_HEAP_H
#define SHIP3OUT_MODERN_HEAP_H

#include <stdint.h>
#include "heap_blk.h"

/* Best-fit allocation: rear or front of the selected free block, respectively.
 * Requests round to the header's alignment; failure returns NULL. Like the
 * original, arenas must be smaller than 8 MiB and requests must not overflow. */
void *ship_heap_alloc_rear(heap_blk *heap, u32 size); /* Retail: FUN_8011686c. */
void *ship_heap_alloc_front(heap_blk *heap, u32 size); /* Retail: FUN_80116a54. */
/* Free by payload address, coalescing adjacent free list nodes. */
void ship_heap_free(heap_blk *heap, uintptr_t block); /* Retail: FUN_80116dbc. */

/* Configure native arena bounds and initialize both through the game routine.
 * Each arena must hold a header and at least one aligned payload.
 * Reinitialization invalidates all allocations in both arenas. */
void ship_heap_init(void *temp, u32 temp_bytes, void *main, u32 main_bytes);
/* base must be one of the configured arena headers. second is either NULL or
 * an aligned header boundary leaving room for a header at each side.
 * A non-NULL boundary reserves the prefix and leaves the tail free. */
void ship_heap_reset(void *base, void *second); /* Retail: FUN_80116c40. */
void ship_heap_report(heap_blk *heap, const char *label); /* Retail: FUN_80116ec0. */

extern heap_blk *ship_temp_heap; /* Retail: DAT_8019862c. */
extern heap_blk *ship_main_heap; /* Retail: DAT_801d1b8c. */
extern heap_blk *ship_active_heap; /* Retail: DAT_8018f098. */
extern s32 stream_threshold;

#endif
