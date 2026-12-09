/* Compare the retail SquareRoot0 instructions with the shared C body.
 * Every signed input bit pattern is supported, including retail's reads
 * into the preceding sine table for negative arguments. */
#include "wipe/gte.h"
#if defined(SHIP_MATH_PSYZ)
#include <psyz.h>
#define gte_write_data(g, i, v) ((void)(g), Psyz_GteDataWrite(i, v))
#define gte_write_ctrl(g, i, v) ((void)(g), Psyz_GteCtrlWrite(i, v))
#define gte_read_data(g, i) ((void)(g), Psyz_GteDataRead(i))
#define gte_read_ctrl(g, i) ((void)(g), Psyz_GteCtrlRead(i))
#else
#include "gte_math.h"
#endif

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t inputs[600000];
static unsigned count;

static int compare_input(const void *left, const void *right)
{
    uint32_t a = *(const uint32_t *)left, b = *(const uint32_t *)right;
    return a > b ? 1 : a < b ? -1 : 0;
}

static void prepare_inputs(void)
{
    /* Exhaust small magnitudes of both signs, including zero and -1. */
    for (uint32_t i = 0; i < 65536; ++i) {
        inputs[count++] = i;
        inputs[count++] = ~i;
    }
    /* Every normalization-table interval at every exponent: both edges,
     * the midpoint, and the immediately preceding input. */
    for (unsigned shift = 0; shift <= 24; shift += 2)
        for (uint64_t mantissa = 64; mantissa < 256; ++mantissa) {
            uint64_t base = mantissa << shift, span = UINT64_C(1) << shift;
            if (base + span - 1 > INT32_MAX) continue;
            uint32_t values[4] = {base - 1, base, base + span / 2, base + span - 1};
            for (unsigned i = 0; i < 4; ++i) {
                inputs[count++] = values[i];
                inputs[count++] = ~values[i];
            }
        }
    /* A true integer sqrt is not an interchangeable implementation:
     * inspect every square boundary throughout the positive s32 range. */
    for (uint32_t root = 256; root <= 46340; ++root)
        for (int offset = -1; offset <= 1; ++offset) {
            uint32_t value = root * root + offset;
            inputs[count++] = value;
            inputs[count++] = ~value;
        }
    uint32_t random = 0x6d2b79f5u;
    for (unsigned i = 0; i < 65536; ++i) {
        random ^= random << 13; random ^= random >> 17; random ^= random << 5;
        inputs[count++] = random;
    }
    assert(count <= sizeof inputs / sizeof inputs[0]);
    qsort(inputs, count, sizeof inputs[0], compare_input);
    unsigned unique = 0;
    for (unsigned i = 0; i < count; ++i)
        if (!i || inputs[i] != inputs[i - 1]) inputs[unique++] = inputs[i];
    count = unique;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *output = fopen(argv[1], "wb");
    assert(output);
    prepare_inputs();
    Gte *gte = malloc(sizeof *gte);
    assert(gte);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)gte > UINT32_MAX);
#endif
#ifndef SHIP_MATH_PSYZ
    gte_reset(gte);
#endif
    unsigned negative = 0;
    for (unsigned case_index = 0; case_index < count; ++case_index) {
        uint32_t value = inputs[case_index], before[64];
        for (unsigned i = 0; i < 32; ++i) {
            gte_write_data(gte, i, (value ^ 0x5a39c7e1u) + i * 0x1234567u);
            gte_write_ctrl(gte, i, (value ^ 0x83ca16f2u) - i * 0x7654321u);
        }
        for (unsigned i = 0; i < 32; ++i) {
            before[i] = gte_read_data(gte, i);
            before[i + 32] = gte_read_ctrl(gte, i);
        }
        uint32_t returned;
        int32_t argument;
        memcpy(&argument, &value, sizeof argument);
#ifdef SHIP_MATH_PSYZ
        returned = SquareRoot0(argument);
#else
        returned = ship_square_root0(gte, argument);
#endif
        for (unsigned i = 0; i < 32; ++i) {
            if (i != 30 && i != 31) assert(gte_read_data(gte, i) == before[i]);
            assert(gte_read_ctrl(gte, i) == before[i + 32]);
        }
        assert(gte_read_data(gte, 30) == value);
        uint32_t record[66] = {value, returned};
        for (unsigned i = 0; i < 32; ++i) {
            record[2 + i] = gte_read_data(gte, i);
            record[34 + i] = gte_read_ctrl(gte, i);
        }
        assert(fwrite(record, sizeof record, 1, output) == 1);
        negative += value >> 31;
    }
    assert(fclose(output) == 0);
    printf("SquareRoot0: pointers=%zu; %u unique inputs (%u negative); result, LZCS/LZCR and all other GTE registers checked\n",
           sizeof(void *), count, negative);
    free(gte);
    return 0;
}
