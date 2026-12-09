/* Actual retail SDK entries versus native SDK, including every GTE register.
 * Matrix/translation/fog setup is followed by transforms and cross products;
 * output aliases both input vectors, and untouched pad/guard bytes are checked.
 * ratan2 includes nontrapping INT32_MIN pairs and their wrapped absolute values;
 * the INT32_MIN/zero axis pairs trap on retail division and are not valid calls. */
#include "wipe/gte.h"
#include "asset.h"
#include <psyz.h>
#include <libgte.h>
#include "gte_state.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *output;
static unsigned cases;
static uint32_t random_state = 0x19218a2b;
static Gte *gte;

static uint32_t Random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static void Record(unsigned op, int32_t returned, const unsigned char result[24])
{
    unsigned char record[(2 + 6 + 64) * 4];
    ship_asset_put32(record, op);
    ship_asset_put32(record + 4, returned);
    memcpy(record + 8, result, 24);
    for (unsigned i = 0; i < 64; ++i)
        ship_asset_put32(record + 32 + i * 4,
                         i < 32 ? gte_read_data(gte, i) : gte_read_ctrl(gte, i - 32));
    assert(fwrite(record, sizeof record, 1, output) == 1);
    ++cases;
}

static void Sequence(unsigned scenario, int32_t a, int32_t b)
{
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t value = Random();
        if (i < 32)
            gte_write_data(gte, i, value);
        else
            gte_write_ctrl(gte, i - 32, value);
    }
    MATRIX matrix;
    memset(&matrix, 0xa7, sizeof matrix);
    for (unsigned row = 0; row < 3; ++row) {
        for (unsigned col = 0; col < 3; ++col)
            matrix.m[row][col] = Random();
        matrix.t[row] = Random();
    }
    SVECTOR small = {Random(), Random(), Random(), (int16_t)0x8877};
    VECTOR v0 = {(int32_t)Random(), (int32_t)Random(), (int32_t)Random(), 0x11223344};
    VECTOR v1 = {(int32_t)Random(), (int32_t)Random(), (int32_t)Random(), 0x55667788};
    for (unsigned op = 0; op < 15; ++op) {
        unsigned char result[24];
        memset(result, 0x5a, sizeof result);
        int32_t returned = 0;
        union {
            VECTOR value;
            unsigned char bytes[24];
        } left, right, dest;
        memset(&left, 0x5a, sizeof left);
        memset(&right, 0x5a, sizeof right);
        memset(&dest, 0x5a, sizeof dest);
        left.value = v0;
        right.value = v1;
        VECTOR *out = scenario % 3 == 1   ? &left.value
                      : scenario % 3 == 2 ? &right.value
                                          : &dest.value;
        int flag = 0x5a5a5a5a;
        switch (op) {
        case 0:
            InitGeom();
            break;
        case 1:
            SetGeomOffset(a, b);
            break;
        case 2:
            SetGeomScreen(a);
            break;
        case 3:
            SetRotMatrix(&matrix);
            break;
        case 4:
            SetTransMatrix(&matrix);
            break;
        case 5:
            SetLightMatrix(&matrix);
            break;
        case 6:
            SetBackColor(a, b, (int32_t)((uint32_t)a ^ (uint32_t)b));
            break;
        case 7:
            SetColorMatrix(&matrix);
            break;
        case 8:
            SetFogFar(a, b);
            break;
        case 9:
            RotTrans(&small, &dest.value, &flag);
            memcpy(result, dest.bytes, 24);
            ship_asset_put32(result + 16, flag);
            break;
        case 10:
            assert(OuterProduct12(&left.value, &right.value, out) == out);
            memcpy(result, out, 24);
            break;
        case 11:
            returned = ratan2(a, b);
            break;
        case 12:
            returned = rsin(a);
            break;
        case 13:
            returned = rcos(a);
            break;
        case 14:
            ApplyRotMatrix(&small, &dest.value);
            memcpy(result, dest.bytes, 24);
            break;
        }
        Record(op, returned, result);
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    output = fopen(argv[1], "wb");
    assert(output);
    Gte state = {0};
    gte = &state;
    Gte *previous = ship_psyz_gte_bind(gte);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)gte > UINT32_MAX);
#endif
    const int32_t edge[] = {0,      1,       -1,      63,        -64,       255,
                            -256,   4095,    -4096,   32767,     -32768,    65536,
                            -65536, 2097151, 2097152, INT32_MAX, -INT32_MAX};
    unsigned scenario = 0;
    for (unsigned i = 0; i < sizeof edge / sizeof *edge; ++i)
        for (unsigned j = 0; j < sizeof edge / sizeof *edge; ++j) {
            /* Fog's retail divide-by-zero/overflow BREAK is not a valid SDK
             * call; angle zero/zero is separately valid and covered below. */
            if (edge[j] == 0)
                continue;
            Sequence(scenario++, edge[i], edge[j]);
        }
    for (unsigned i = 0; i < 2048; ++i) {
        int32_t a = Random(), b = Random();
        if (a == INT32_MIN)
            a = 0;
        if (!b || b == INT32_MIN || b == -1)
            b = 256;
        Sequence(scenario++, a, b);
    }
    /* Angle axes, including the defined zero/zero result, do not call fog. */
    for (unsigned i = 0; i < sizeof edge / sizeof *edge; ++i) {
        unsigned char result[24];
        memset(result, 0x5a, sizeof result);
        int32_t returned;
        returned = ratan2(edge[i], 0);
        Record(11, returned, result);
    }
    /* Nontrapping wrapped ABS(INT32_MIN), in both argument positions.
     * Keep these after the existing capture; all earlier records survive. */
    const int32_t angle_edge[] = {INT32_MIN, INT32_MIN + 1, -INT32_MAX,
        -2097152, -2097151, -1, 1, 2097151, 2097152, INT32_MAX};
    for (unsigned i = 0; i < sizeof angle_edge / sizeof *angle_edge; ++i)
        for (unsigned side = 0; side < (i ? 2u : 1u); ++side) {
            int32_t a = side ? angle_edge[i] : INT32_MIN;
            int32_t b = side ? INT32_MIN : angle_edge[i];
            unsigned char result[24];
            memset(result, 0x5a, sizeof result);
            int32_t returned;
            returned = ratan2(a, b);
            Record(11, returned, result);
        }
    ship_psyz_gte_bind(previous);
    assert(fclose(output) == 0);
    printf("PSY-Z geometry: %u sequences, %u retail SDK calls; all registers, scalar results and "
           "alias guards captured\n",
           scenario, cases);
    return 0;
}
