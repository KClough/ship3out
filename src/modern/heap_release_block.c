/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdint.h>
#include "heap_blk.h"
#include "bios_libc.h"

extern const char error_dfree_not_found[];

void ship_heap_free(heap_blk *arg0, uintptr_t arg1)
{
    heap_blk *found_next;
    heap_blk *node;
    heap_blk *prev;
    heap_blk *next_next;

    node = arg0;
    prev = 0;
    if (node != 0) {
        do {
            if ((uintptr_t)node->block == arg1) {
                found_next = node->next;
                arg0->used += node->size;
                if (found_next != 0 && found_next->flag == 0) {
                    node->size += (u32)sizeof(heap_blk) + found_next->size;
                    next_next = found_next->next;
                    node->next = next_next;
                    arg0->used += (u32)sizeof(heap_blk);
                }
                if (prev == 0 || prev->flag == 1) {
                    node->flag = 0;
                    return;
                }
                prev->size += (u32)sizeof(heap_blk) + node->size;
                next_next = node->next;
                prev->next = next_next;
                arg0->used += (u32)sizeof(heap_blk);
                return;
            }
            prev = node;
            node = node->next;
        } while (node != 0);
    }
    ship_bios_printf(stdout,error_dfree_not_found);
}
