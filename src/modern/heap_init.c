/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdint.h>
#include "heap_blk.h"

extern heap_blk *ship_temp_heap;
extern u8 *ship_heap_temp_end, *ship_heap_main_end;

void ship_heap_reset(void *base, void *second)
{
    heap_blk *head = base;
    heap_blk *tail = second;

    /* Native allocations have no PS1 segment bit or code-image ceiling. */
    s32 available = (s32)((head == ship_temp_heap ? ship_heap_temp_end : ship_heap_main_end) - (u8 *)base);
    if (second == 0) {
        head->flag = 0;
        head->size = available - (u32)sizeof(heap_blk);
        head->block = (u8 *)(head + 1);
        head->next = 0;
        head->used = available - (u32)sizeof(heap_blk);
        return;
    }
    /* A used block up to the second header, then one free block to the end. */
    s32 first_size = (s32)((uintptr_t)second - (uintptr_t)base - sizeof(heap_blk));
    head->size = first_size;
    head->flag = 1;
    head->block = (u8 *)(head + 1);
    head->next = tail;
    head->used = (available - first_size) - (2 * (u32)sizeof(heap_blk));
    tail->flag = 0;
    tail->block = (u8 *)(tail + 1);
    tail->next = 0;
    tail->size = head->used;
}
