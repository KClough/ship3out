/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdint.h>
#include "heap_blk.h"
#include "bios_libc.h"

extern heap_blk *ship_temp_heap;
extern const char heap_name_temp[];
extern const char heap_name_main[];
extern const char format_heap_request[];
extern const char error_heap_contiguous[];

extern s32 stream_threshold;
extern heap_blk *ship_main_heap;

void *ship_heap_alloc_rear(heap_blk *heap, u32 size)
{
	heap_blk *best = 0;
	u32 best_size = 0x800000u;

	size = (size + __alignof__(heap_blk) - 1u) & ~(__alignof__(heap_blk) - 1u);
	for (heap_blk *node = heap; node != 0; node = node->next) {
		if (node->size >= size + (u32)sizeof(heap_blk) && (s32)node->size < (s32)best_size
		    && node->flag == 0) {
			best_size = node->size;
			best = node;
		}
		if (node->size == size && node->flag == 0) {
			node->flag = 1;
			heap->used -= size;
			return node->block;
		}
	}
	if (best == 0) {
		ship_bios_printf(stdout, error_heap_contiguous,
		                 heap == ship_temp_heap ? heap_name_temp : heap_name_main);
		ship_bios_printf(stdout, format_heap_request, size, heap->used);
		/* Retail then scans for the largest free block and discards it. */
		return 0;
	}
	/* Split the allocation off the best block's tail. */
	u32 remain = best->size - (u32)sizeof(heap_blk) - size;
	heap_blk *blk = (heap_blk *)(best->block + remain);
	best->size = remain;
	blk->flag = 1;
	blk->size = size;
	blk->block = (u8 *)(blk + 1);
	blk->next = best->next;
	best->next = blk;
	heap->used = heap->used - (u32)sizeof(heap_blk) - size;
	if (heap == ship_main_heap && (s32)heap->used < (s32)stream_threshold)
		stream_threshold = (s32)heap->used;
	return blk->block;
}
