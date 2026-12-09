#define _POSIX_C_SOURCE 200809L
#include "heap.h"

#include <assert.h>
#include <stdalign.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

_Static_assert(sizeof(u32) == 4 && sizeof(s32) == 4, "game words stay 32-bit");
_Static_assert(16 % alignof(heap_blk) == 0, "boundary steps must be aligned");

/* Link the game's actual report data, not a test replacement. */
extern const char heap_report_name_temp[];
extern const char heap_report_name_main[];
extern const char format_heap_report[];
extern const char plural_empty[];
extern const char plural_s[];

#define MAIN_BYTES 8192u
#define TEMP_BYTES 4096u
#define PREFIX_BYTES 2048u

struct heap_counts {
    u32 free_bytes;
    u32 used_bytes;
    u32 free_blocks;
    u32 used_blocks;
};

/* Every header and payload must exactly tile the configured arena. */
static struct heap_counts check(heap_blk *heap, u32 bytes)
{
    struct heap_counts counts = {0};
    const u8 *end = (const u8 *)heap + bytes;
    u32 nodes = 0;
    u32 total = 0;
    for (const heap_blk *node = heap; node; node = node->next) {
        assert(++nodes <= bytes / sizeof *heap);
        assert((uintptr_t)node % alignof(heap_blk) == 0);
        assert((const u8 *)node >= (const u8 *)heap);
        assert((const u8 *)(node + 1) <= end);
        assert(node->block == (const u8 *)(node + 1));
        assert(node->size <= (u32)(end - node->block));
        assert(node->size % alignof(heap_blk) == 0);
        total += (u32)sizeof *node + node->size;
        if (node->flag) {
            assert(node->flag == 1);
            counts.used_bytes += node->size;
            ++counts.used_blocks;
        } else {
            counts.free_bytes += node->size;
            ++counts.free_blocks;
        }
        if (node->next) {
            assert((const u8 *)node->next == node->block + node->size);
            assert(node->flag || node->next->flag);
        } else {
            assert(node->block + node->size == end);
        }
    }
    assert(total == bytes);
    assert(heap->used == counts.free_bytes);
    return counts;
}

static void single_free(heap_blk *heap, u32 bytes)
{
    struct heap_counts counts = check(heap, bytes);
    assert(heap->flag == 0);
    assert(heap->size == bytes - sizeof *heap);
    assert(heap->next == NULL);
    assert(counts.free_blocks == 1 && counts.used_blocks == 0);
}

static void payload(const u8 *data, u32 bytes, u8 value)
{
    for (u32 i = 0; i < bytes; ++i)
        assert(data[i] == value);
}

/* Derive expected prose from the linked original strings. Only arena identity
 * and the live accounting are under test, not incidental report wording. */
static void report(heap_blk *heap, u32 bytes, const char *name, const char *label)
{
    struct heap_counts counts = heap ? check(heap, bytes) : (struct heap_counts){0};
    char expected[512];
    int prefix = snprintf(expected, sizeof expected, "%s", name);
    assert(prefix >= 0 && (size_t)prefix < sizeof expected);
    int suffix = snprintf(expected + prefix, sizeof expected - (size_t)prefix,
                          format_heap_report, label,
                          (int)counts.free_bytes, (int)counts.free_blocks,
                          counts.free_blocks == 1 ? plural_empty : plural_s,
                          (int)counts.used_bytes, (int)counts.used_blocks,
                          counts.used_blocks == 1 ? plural_empty : plural_s);
    assert(suffix >= 0 && (size_t)suffix < sizeof expected - (size_t)prefix);

    assert(fflush(stdout) == 0);
    FILE *capture = tmpfile();
    assert(capture);
    int saved = dup(fileno(stdout));
    assert(saved >= 0);
    assert(dup2(fileno(capture), fileno(stdout)) >= 0);
    if (setenv("SHIP3OUT_VERBOSE", "1", 1)) abort();
    ship_heap_report(heap, label);
    if (unsetenv("SHIP3OUT_VERBOSE")) abort();
    assert(fflush(stdout) == 0);
    assert(dup2(saved, fileno(stdout)) >= 0);
    assert(close(saved) == 0);
    rewind(capture);
    char actual[512];
    size_t length = fread(actual, 1, sizeof actual - 1, capture);
    assert(!ferror(capture) && feof(capture));
    actual[length] = '\0';
    assert(strcmp(actual, expected) == 0);
    assert(fclose(capture) == 0);
}

static void startup(heap_blk *main_heap, heap_blk *temp_heap)
{
    ship_heap_init(temp_heap, TEMP_BYTES, main_heap, MAIN_BYTES);
    single_free(main_heap, MAIN_BYTES);
    single_free(temp_heap, TEMP_BYTES);

    /* Both allocators update the main heap's low-water mark, never temp's;
     * host address ordering must not choose the arena. */
    s32 threshold = stream_threshold;
    u8 *block = ship_heap_alloc_front(ship_temp_heap, 64);
    assert(block == temp_heap->block && stream_threshold == threshold);
    ship_heap_free(temp_heap, (uintptr_t)block);
    block = ship_heap_alloc_front(ship_active_heap, 64);
    assert(block == main_heap->block);
    assert(stream_threshold == (s32)main_heap->used);
    ship_heap_free(main_heap, (uintptr_t)block);
    block = ship_heap_alloc_rear(ship_main_heap, 128);
    assert(block == (u8 *)main_heap + MAIN_BYTES - 128);
    assert(stream_threshold == (s32)main_heap->used);
    ship_heap_free(main_heap, (uintptr_t)block);
    threshold = stream_threshold;
    block = ship_heap_alloc_rear(ship_temp_heap, 64);
    assert(block == (u8 *)temp_heap + TEMP_BYTES - 64);
    assert(stream_threshold == threshold);
    ship_heap_free(temp_heap, (uintptr_t)block);
    single_free(main_heap, MAIN_BYTES);
    single_free(temp_heap, TEMP_BYTES);
}

static void reserved(heap_blk *heap, u32 bytes, u32 offset)
{
    ship_heap_reset(heap, (u8 *)heap + offset);
    assert(heap->flag == 1);
    assert(heap->size == offset - sizeof *heap);
    assert(heap->next == (heap_blk *)((u8 *)heap + offset));
    assert(heap->next->flag == 0 && heap->next->next == NULL);
    assert(heap->next->size == bytes - offset - sizeof *heap);
    assert(heap->used == bytes - offset - sizeof *heap);
    check(heap, bytes);
}

static void boundary_lifecycle(heap_blk *main_heap, heap_blk *temp_heap)
{
    startup(main_heap, temp_heap);
    report(main_heap, MAIN_BYTES, heap_report_name_main, "startup main");
    report(temp_heap, TEMP_BYTES, heap_report_name_temp, "startup temp");
    /* Retail's null report takes the below-code-image (temp) name branch. */
    report(NULL, 0, heap_report_name_temp, "no arena");

    /* The lower-addressed arena is main; its bounds differ from temp's. */
    reserved(main_heap, MAIN_BYTES, 1024);
    single_free(temp_heap, TEMP_BYTES);
    report(main_heap, MAIN_BYTES, heap_report_name_main, "reserved main");
    ship_heap_reset(main_heap, NULL);
    single_free(main_heap, MAIN_BYTES);

    reserved(temp_heap, TEMP_BYTES, PREFIX_BYTES);
    const u32 header = sizeof *temp_heap;
    u8 *front = ship_heap_alloc_front(temp_heap, 96);
    u8 *rear = ship_heap_alloc_rear(temp_heap, 160);
    assert(front && rear);
    assert(front == (u8 *)temp_heap + PREFIX_BYTES + header);
    assert(rear == (u8 *)temp_heap + TEMP_BYTES - 160);
    memset(front, 0xa5, 96);
    memset(rear, 0x5a, 160);
    payload(front, 96, 0xa5);
    payload(rear, 160, 0x5a);
    report(temp_heap, TEMP_BYTES, heap_report_name_temp, "reserved temp");
    ship_heap_free(temp_heap, (uintptr_t)front);
    ship_heap_free(temp_heap, (uintptr_t)rear);
    ship_heap_reset(temp_heap, NULL);
    single_free(temp_heap, TEMP_BYTES);
    single_free(main_heap, MAIN_BYTES);
}

int main(void)
{
    void *memory = malloc(MAIN_BYTES + TEMP_BYTES);
    assert(memory);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)memory > UINT32_MAX);
#endif
    assert((uintptr_t)memory % alignof(heap_blk) == 0);
    memset(memory, 0xa5, MAIN_BYTES + TEMP_BYTES);
    heap_blk *main_heap = memory;
    heap_blk *temp_heap = (heap_blk *)((u8 *)memory + MAIN_BYTES);
    assert((uintptr_t)temp_heap > (uintptr_t)main_heap);

    /* Startup must overwrite stale state, not depend on BSS zeros. */
    stream_threshold = 123;
    boundary_lifecycle(main_heap, temp_heap);
    free(memory);
    printf("native heap (pointers=%zu) lifecycle: startup, reserved prefix and diagnostics passed\n", sizeof(void *));
    return 0;
}
