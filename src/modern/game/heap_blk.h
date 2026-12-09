#ifndef HEAP_BLK_H
#define HEAP_BLK_H

#include <psyz/types.h>

typedef struct heap_blk {
    /* uint64_t may require stronger alignment than a pointer.
     * sizeof(header) keeps every payload and split aligned. */
    _Alignas(uint64_t) u32 flag;
    u32 size;
    u32 used;
    u8 *block;
    struct heap_blk *next;
} heap_blk;

#endif
