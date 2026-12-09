/* Call the native event archive and record its output for the retail capture check.
 * Captures contain only fixed-width scalars and sentinel-backed scalar bytes,
 * never pointers or machine state. No frame timing or event dispatcher claim. */
#include "event_core.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(u32) == 4 && sizeof(s16) == 2, "retail scalar widths");
_Static_assert(sizeof(MATRIX) == 32 && offsetof(MATRIX, t) == 20,
               "scalar-only retail matrix layout");
_Static_assert(_Alignof(MATRIX) <= 4 && _Alignof(u32) <= 4,
               "four-byte aligned fixture storage");

enum {
    DECODER_BYTES = 65664,
    MATRIX_BYTES = 256,
    ARENA_BYTES = DECODER_BYTES + MATRIX_BYTES,
    GUEST_ARENA = 0x80050000,
    CENTER = 32784,
    SEPARATE_OUTPUT = 65632
};

static uint8_t *arena;

static void scalar(FILE *output, uint32_t value)
{
    uint8_t bytes[4];
    for (unsigned i = 0; i < 4; ++i) bytes[i] = (uint8_t)(value >> (8 * i));
    assert(fwrite(bytes, sizeof bytes, 1, output) == 1);
}

static uint32_t decode(size_t buffer, int16_t index, size_t destination)
{
    return ship_event_operation(arena + buffer, index, (uint32_t *)(arena + destination));
}

static void copy_matrix(size_t source, size_t destination, uint8_t rotation)
{
    ship_matrix_copy_part((const MATRIX *)(arena + source),
                          (MATRIX *)(arena + destination), rotation);
}

static unsigned decoder_cases(FILE *output, uint8_t *before)
{
    static const int16_t indices[] = {
        INT16_MIN, INT16_MIN + 1, -1025, -17, -1, 0, 1, 15,
        INT16_MAX - 2, INT16_MAX - 1, INT16_MAX
    };
    static const uint8_t payloads[][16] = {
        {0},
        {255, 255, 255, 255, 255, 255, 255, 255,
         255, 255, 255, 255, 255, 255, 255, 255},
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
        {0x78, 0x56, 0x34, 0x12, 0xef, 0xcd, 0xab, 0x89,
         0, 0, 0, 0x80, 0xff, 0xff, 0xff, 0x7f}
    };
    static const uint8_t opcodes[] = {0, 0x80, 0xff, 0x23};
    static const int alias_deltas[] = {-8, -4, 0, 4, 8, 12, 16};
    unsigned count = 0;
    for (unsigned index_case = 0; index_case < sizeof indices / sizeof *indices; ++index_case)
        for (unsigned alignment = 0; alignment < 4; ++alignment)
            for (unsigned pattern = 0; pattern < sizeof payloads / sizeof *payloads; ++pattern)
                for (unsigned alias = 0; alias <= sizeof alias_deltas / sizeof *alias_deltas; ++alias) {
                    int16_t index = indices[index_case];
                    size_t buffer = CENTER + alignment;
                    /* Compute signed16(index + 1) without an out-of-range
                     * signed cast in the fixture itself. All pointers remain
                     * within the allocated centered arena, even at 32767. */
                    int next = index == INT16_MAX ? INT16_MIN : (int)index + 1;
                    size_t opcode_at = (size_t)((int)buffer + index);
                    size_t payload_at = (size_t)((int)buffer + next);
                    size_t destination = SEPARATE_OUTPUT;
                    if (alias != 0)
                        destination = (size_t)((int)(payload_at & ~(size_t)3) + alias_deltas[alias - 1]);
                    assert(payload_at >= 16 && payload_at + 32 <= DECODER_BYTES);
                    assert(destination >= 8 && destination + 24 <= DECODER_BYTES);
                    memset(arena, 0xa5, DECODER_BYTES);
                    memcpy(arena + payload_at, payloads[pattern], 16);
                    arena[opcode_at] = opcodes[pattern];
                    memcpy(before, arena, DECODER_BYTES);
                    uint32_t opcode = decode(buffer, index, destination);
                    assert(opcode == opcodes[pattern]);
                    /* Check all bytes outside the four-word destination, not
                     * just the guards emitted below. Aliasing is intentionally
                     * compared against the recorded retail result. */
                    assert(memcmp(arena, before, destination) == 0);
                    assert(memcmp(arena + destination + 16, before + destination + 16,
                                  DECODER_BYTES - destination - 16) == 0);
                    uint32_t words[4];
                    memcpy(words, arena + destination, sizeof words);
                    if (alias == 0) {
                        static const uint32_t expected[][4] = {
                            {0, 0, 0, 0},
                            {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX},
                            {0x03020100u, 0x07060504u, 0x0b0a0908u, 0x0f0e0d0cu},
                            {0x12345678u, 0x89abcdefu, 0x80000000u, 0x7fffffffu}
                        };
                        assert(memcmp(words, expected[pattern], sizeof words) == 0);
                    }
                    scalar(output, 0); scalar(output, (uint32_t)(int32_t)index);
                    scalar(output, alignment); scalar(output, pattern); scalar(output, alias);
                    scalar(output, opcode);
                    for (unsigned i = 0; i < 4; ++i) scalar(output, words[i]);
                    /* Entire sentinel-filled output plus guards; both source
                     * neighborhoods also expose stores into unread payloads. */
                    assert(fwrite(arena + destination - 8, 32, 1, output) == 1);
                    assert(fwrite(arena + payload_at - 16, 48, 1, output) == 1);
                    assert(fwrite(arena + opcode_at - 8, 24, 1, output) == 1);
                    ++count;
                }
    return count;
}

static unsigned matrix_cases(FILE *output, uint8_t *before)
{
    /* Disjoint, self, and every four-byte displacement within a matrix in
     * either direction. The malloc-backed region has no declared struct type;
     * byte initialization/snapshots never dereference a misaligned or punned
     * fixture lvalue. During a call, overlapping selected scalar accesses are
     * consistently short (rotation) or int (translation). */
    static const unsigned destinations[] = {
        128, 64, 36, 40, 44, 48, 52, 56, 60, 68, 72, 76, 80, 84, 88, 92
    };
    unsigned count = 0;
    uint8_t *matrix = arena + DECODER_BYTES;
    for (unsigned pattern = 0; pattern < 3; ++pattern)
        for (unsigned alias = 0; alias < sizeof destinations / sizeof *destinations; ++alias)
            for (unsigned rotation = 0; rotation < 256; ++rotation) {
                for (unsigned i = 0; i < MATRIX_BYTES; ++i)
                    matrix[i] = pattern == 0 ? (uint8_t)(0xa5u ^ (i * 37u)) :
                                pattern == 1 ? (uint8_t)(i * 61u + 19u) :
                                (uint8_t)(0xffu - i);
                memcpy(before, matrix, MATRIX_BYTES);
                size_t destination = destinations[alias];
                copy_matrix(DECODER_BYTES + 64, DECODER_BYTES + destination,
                            (uint8_t)rotation);
                size_t first = rotation ? 0 : offsetof(MATRIX, t);
                size_t bytes = rotation ? sizeof(((MATRIX *)0)->m) : sizeof(((MATRIX *)0)->t);
                /* Covers the entire destination's unselected fields/padding,
                 * the complete source and all surrounding sentinel storage. */
                assert(memcmp(matrix, before, destination + first) == 0);
                assert(memcmp(matrix + destination + first + bytes,
                              before + destination + first + bytes,
                              MATRIX_BYTES - destination - first - bytes) == 0);
                if (alias == 0)
                    assert(memcmp(matrix + destination + first, before + 64 + first, bytes) == 0);
                if (alias == 1) assert(memcmp(matrix, before, MATRIX_BYTES) == 0);
                scalar(output, 1); scalar(output, pattern);
                scalar(output, alias); scalar(output, rotation);
                assert(fwrite(matrix, MATRIX_BYTES, 1, output) == 1);
                ++count;
            }
    return count;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *output = fopen(argv[1], "wb");
    assert(output);
    arena = malloc(ARENA_BYTES);
    assert(arena);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)arena > UINT32_MAX);
#endif
    uint8_t *before = malloc(DECODER_BYTES);
    assert(before);
    unsigned decoded = decoder_cases(output, before);
    unsigned copied = matrix_cases(output, before);
    assert(fclose(output) == 0);
    printf("event core: %u decoder cases, %u selective matrix cases\n", decoded, copied);
    free(before);
    free(arena);
    return 0;
}
