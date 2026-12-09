#include "heap.h"

#include <assert.h>
#include <stdalign.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(_Alignof(heap_blk) >= _Alignof(uint64_t), "native payload scalar alignment");
_Static_assert(_Alignof(heap_blk) >= _Alignof(void *), "native payload pointer alignment");
_Static_assert(sizeof(u32) == 4 && sizeof(s32) == 4, "game scalars stay 32-bit");

#define ARENA_BYTES 4096u

static void reset(heap_blk *heap)
{
    ship_heap_reset(heap, NULL);
    stream_threshold = 0x00800000;
}

/* Walk actual list invariants, including accounting, not just return values. */
static void check(heap_blk *heap)
{
    u32 free_bytes = 0;
    const u8 *end = (const u8 *)heap + ARENA_BYTES;
    for (const heap_blk *node = heap; node; node = node->next) {
        assert((uintptr_t)node % alignof(heap_blk) == 0);
        assert(node->block == (const u8 *)(node + 1));
        assert(node->block + node->size <= end);
        if (!node->flag) free_bytes += node->size;
        if (node->next) {
            assert((const u8 *)node->next == node->block + node->size);
            assert(node->flag || node->next->flag);
        } else {
            assert(node->block + node->size == end);
        }
    }
    assert(heap->used == free_bytes);
}

int main(void)
{
    heap_blk *heap = malloc(2 * ARENA_BYTES);
    assert(heap);
    /* A truncated free address must fail these scenarios, not accidentally
     * work because a special low-address allocator hid the conversion bug. */
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)heap > UINT32_MAX);
#endif
    const u32 header = sizeof *heap;
    const u32 capacity = ARENA_BYTES - header;
    const u32 alignment = alignof(heap_blk);
    const u32 front_bytes = (13 + alignment - 1) & ~(alignment - 1);
    const u32 rear_bytes = (17 + alignment - 1) & ~(alignment - 1);
    ship_heap_init(heap, ARENA_BYTES, (u8 *)heap + ARENA_BYTES, ARENA_BYTES);
    s32 initial_threshold = stream_threshold;

    u8 *front = ship_heap_alloc_front(heap, 13);
    assert(front == heap->block);
    assert(heap->size == front_bytes);
    assert(heap->used == capacity - front_bytes - header);
    /* Front allocation updates the main heap's low-water mark, not temp's. */
    assert(stream_threshold == initial_threshold);
    memset(front, 0xa5, 13);
    u8 *rear = ship_heap_alloc_rear(heap, 17);
    assert(rear == (u8 *)heap + ARENA_BYTES - rear_bytes);
    assert(heap->used == capacity - front_bytes - rear_bytes - 2 * header);
    assert(stream_threshold == initial_threshold);
    memset(rear, 0x5a, 17);
    check(heap);

    /* Free both ends in both orders: next-only and previous+next coalescing. */
    ship_heap_free(heap, (uintptr_t)front);
    assert(rear[0] == 0x5a && rear[16] == 0x5a);
    check(heap);
    ship_heap_free(heap, (uintptr_t)rear);
    assert(heap->next == NULL && heap->size == capacity && heap->used == capacity);
    check(heap);
    reset(heap);
    front = ship_heap_alloc_front(heap, 13);
    rear = ship_heap_alloc_rear(heap, 17);
    ship_heap_free(heap, (uintptr_t)rear);
    check(heap);
    ship_heap_free(heap, (uintptr_t)front);
    assert(heap->next == NULL && heap->used == capacity);
    check(heap);

    /* Fragment the arena: exact fit must win over a previously found candidate. */
    reset(heap);
    u8 *a = ship_heap_alloc_front(heap, 64);
    u8 *b = ship_heap_alloc_front(heap, 32);
    u8 *c = ship_heap_alloc_front(heap, 128);
    u8 *d = ship_heap_alloc_front(heap, 32);
    ship_heap_free(heap, (uintptr_t)a);
    ship_heap_free(heap, (uintptr_t)c);
    check(heap);
    assert(ship_heap_alloc_rear(heap, 128) == c);
    assert(ship_heap_alloc_front(heap, 64) == a);
    ship_heap_free(heap, (uintptr_t)c);
    ship_heap_free(heap, (uintptr_t)a);
    /* Best fit selects the 128-byte hole, not the much larger tail. */
    assert(ship_heap_alloc_front(heap, 72) == c);
    check(heap);
    ship_heap_free(heap, (uintptr_t)b);
    ship_heap_free(heap, (uintptr_t)c);
    ship_heap_free(heap, (uintptr_t)d);
    assert(heap->next == NULL && heap->size == capacity && heap->used == capacity);
    check(heap);

    /* Exact-fit full arenas and allocation failure leave accounting intact. */
    reset(heap);
    assert(ship_heap_alloc_front(heap, capacity) == heap->block);
    assert(heap->used == 0 && heap->next == NULL);
    assert(ship_heap_alloc_rear(heap, 8) == NULL);
    assert(heap->used == 0 && heap->flag == 1);
    ship_heap_free(heap, (uintptr_t)heap->block);
    assert(ship_heap_alloc_rear(heap, capacity) == heap->block);
    assert(ship_heap_alloc_front(heap, 8) == NULL);
    ship_heap_free(heap, (uintptr_t)heap->block);
    check(heap);

    free(heap);
    printf("native heap (pointers=%zu): aligned allocations, best fit, exact fit, coalescing and exhaustion passed\n", sizeof(void *));
    return 0;
}
