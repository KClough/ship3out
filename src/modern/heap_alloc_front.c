/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdint.h>
#include "heap_blk.h"
#include "bios_libc.h"

extern heap_blk *ship_temp_heap;
extern const char error_heap_contiguous[];
extern const char heap_name_temp[];
extern const char heap_name_main[];
extern const char format_heap_request[];

extern s32 stream_threshold;
extern heap_blk *ship_main_heap;

void *ship_heap_alloc_front(heap_blk *heap, u32 size)
{
	heap_blk *node;
	heap_blk *best;
	s32 best_size;
	heap_blk *blk;
	s32 remain;

	best = 0;
	best_size = 0x800000;
	size = (size + __alignof__(heap_blk) - 1u) & ~(__alignof__(heap_blk) - 1u);
	node = heap;
	if (node != 0) {
		do {
			if (node->size >= size + (u32)sizeof(heap_blk) && (s32)node->size < best_size
				&& node->flag == 0) {
				best_size = node->size;
				best = node;
			}
			if (node->size == size && node->flag == 0) {
				node->flag = 1;
				heap->used -= size;
				return node->block;
			}
			node = node->next;
		} while (node != 0);
	}
	if (best == 0) {
    ship_bios_printf(stdout,error_heap_contiguous, heap == (heap_blk *)ship_temp_heap ? heap_name_temp : heap_name_main);
    ship_bios_printf(stdout,format_heap_request, size, heap->used);
		best_size = 0;
		node = heap;
		if (node != 0) {
			do {
				if (node->flag == 0 && best_size < (s32)node->size) {
					best_size = node->size;
				}
				node = node->next;
			} while (node != 0);
		}
		return 0;
	}
	blk = (heap_blk *)(best->block + size);
	blk->flag = 0;
	blk->size = best->size - (size + (u32)sizeof(heap_blk));
	blk->block = (u8 *)(blk + 1);
	blk->next = best->next;
	best->next = blk;
	best->size = size;
	best->flag = 1;
	remain = heap->used - (size + (u32)sizeof(heap_blk));
	heap->used = remain;
	if (heap == ship_main_heap && remain < stream_threshold) {
		stream_threshold = remain;
	}
	return best->block;
}
