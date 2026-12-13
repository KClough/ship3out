/* Compare the original MSC02 instructions with G's SDK, including GTE state
 * and the retail lookup's observable reads into the live GPU scalar cache.
 * The image has long->long and short->short entries; long->short uses the
 * same original long entry followed by the SDK's documented narrowing. */
#include "wipe/gte.h"
#include <psyz.h>
#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>
#include "pal.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *output;
static unsigned cases, negative, zero;
static unsigned char indices[512];
static DRAWENV draw;
static DISPENV disp;

static void Check(const int32_t input[3], unsigned kind, unsigned alias)
{
    uint32_t seed = (uint32_t)input[0] ^ (uint32_t)input[1] ^ (uint32_t)input[2];
    for (unsigned i = 0; i < 64; ++i) {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        if (i < 32) Psyz_GteDataWrite(i, seed);
        else Psyz_GteCtrlWrite(i - 32, seed);
    }
    uint32_t record[8] = {kind, 0};
    unsigned char result[24];
    memset(result, 0x5a, sizeof result);
    union { VECTOR wide; SVECTOR small; unsigned char bytes[24]; } source, dest;
    memset(&source, 0xa7, sizeof source);
    memset(&dest, 0x5a, sizeof dest);
    if (alias) memset(&source, 0x5a, sizeof source);
    if (kind == 2) {
        source.small.vx = input[0]; source.small.vy = input[1]; source.small.vz = input[2];
    } else {
        source.wide.vx = input[0]; source.wide.vy = input[1]; source.wide.vz = input[2];
    }
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)&source > UINT32_MAX);
#endif
    if (kind == 0) {
        VectorNormal(&source.wide, alias ? &source.wide : &dest.wide);
        record[1] = Psyz_GteDataRead(30);
    } else {
        long returned = kind == 1
            ? VectorNormalS(&source.wide, alias ? &source.small : &dest.small)
            : VectorNormalSS(&source.small, alias ? &source.small : &dest.small);
        assert(returned == (long)(int32_t)returned);
        record[1] = (uint32_t)returned;
    }
    memcpy(result, alias ? source.bytes : dest.bytes, sizeof result);
    memcpy(&record[2], result, sizeof result);
    /* Include padding/guards and every register, not just normalized xyz. */
    uint32_t regs[64];
    for (unsigned i = 0; i < 64; ++i) {
        regs[i] = i < 32 ? Psyz_GteDataRead(i) : Psyz_GteCtrlRead(i - 32);
    }
    assert(fwrite(record, 8 * sizeof *record, 1, output) == 1);
    assert(fwrite(regs, sizeof regs, 1, output) == 1);
    uint32_t sum = 0;
    for (unsigned i = 0; i < 3; ++i) {
        int32_t component = (int16_t)input[i];
        sum += (uint32_t)(component * component);
    }
    int32_t sq = (int32_t)sum;
    uint32_t magnitude = sq < 0 ? ~sum : sum;
    unsigned lz = (magnitude ? (unsigned)__builtin_clz(magnitude) : 32u) & ~1u;
    int index = (lz >= 24 ? (int32_t)((uint32_t)sq << ((lz - 24) & 31)) : sq >> (24 - lz)) - 64;
    assert(index >= -320 && index < 192);
    indices[index + 320] = 1;
    negative += sq < 0;
    zero += sq == 0;
    ++cases;
}

static void ChangeEnvironment(unsigned scenario)
{
    if (!scenario) {
        ship_psyz_clock_reset();
        ResetGraph(0);
        return;
    }
    struct {
        int16_t clip[4], ofs[2], tw[4];
        uint16_t tpage;
        uint8_t dtd, dfe, isbg, r, g, b;
    } prefix = {{65, 9, 127, 51}, {-7, 11}, {16, 8, 32, 64},
                0x12a, scenario & 1, (scenario >> 1) & 1, (scenario >> 2) & 1,
                scenario * 17, scenario * 29, scenario * 37};
    struct {
        int16_t area[4], screen[4];
        uint8_t interlace, rgb24, pad0, pad1;
    } display = {{7, 3, scenario & 1 ? 320 : 512, 240},
                 {-3, 5, 256, 239}, scenario & 1, (scenario >> 1) & 1, 0, 0};
    _Static_assert(sizeof prefix == 28 && sizeof display == 20, "retail scalar prefixes");
    memset(&draw, 0xa5, sizeof draw);
    memcpy(&draw, &prefix, sizeof prefix);
    memcpy(&disp, &display, sizeof display);
    SetVideoMode(scenario & 1);
    PutDrawEnv(&draw);
    PutDispEnv(&disp);
    if (scenario % 3 == 0) SetDispMask(0);
    assert(DrawSync(0) == 0);
}

static void Vector(const int32_t v[3])
{
    for (unsigned kind = 0; kind < 3; ++kind)
        Check(v, kind, cases % 2);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    output = fopen(argv[1], "wb");
    assert(output);
    /* First exercise the image's initialized (not ResetGraph-invalidated) cache. */
    const int32_t edge[] = {0, 1, -1, 127, 128, 181, 182, 255, 256,
                           4095, 4096, 8191, 16384, 26754, 32767, -32768,
                           0x12345678, INT32_MIN, INT32_MAX};
    for (unsigned a = 0; a < sizeof edge / sizeof *edge; ++a)
        for (unsigned b = 0; b < sizeof edge / sizeof *edge; ++b)
            for (unsigned c = 0; c < sizeof edge / sizeof *edge; ++c) {
                int32_t v[3] = {edge[a], edge[b], edge[c]};
                Vector(v);
            }
    uint32_t random = 0x7b1d5f3a;
    for (unsigned i = 0; i < 32768; ++i) {
        int32_t v[3];
        for (unsigned j = 0; j < 3; ++j) {
            random ^= random << 13; random ^= random >> 17; random ^= random << 5;
            v[j] = random;
        }
        Vector(v);
    }
    /* Axis sweeps visit every positive coefficient interval, not only random
     * mantissas. Each cache state visits all 64 reachable overflow aliases. */
    for (int32_t x = 0; x <= INT16_MAX; ++x) {
        int32_t v[3] = {x, 1, 0};
        Vector(v);
    }
    for (unsigned scenario = 0; scenario <= 24; ++scenario) {
        ChangeEnvironment(scenario);
        int32_t x = 0;
        for (unsigned bucket = 0; bucket < 64; ++bucket) {
            while ((uint32_t)(x * x) >> 24 < bucket) ++x;
            int32_t v[3] = {INT16_MIN, INT16_MIN, x};
            Vector(v);
        }
        int32_t extremes[3] = {INT16_MIN, INT16_MIN, INT16_MIN};
        Vector(extremes);
        int32_t origin[3] = {0, 0, 0};
        Vector(origin);
    }
    unsigned coverage = 0;
    for (unsigned i = 0; i < sizeof indices; ++i) coverage += indices[i] != 0;
    assert(coverage == 258 && negative && zero);
    assert(fclose(output) == 0);
    printf("VectorNormal: pointers=%zu; %u cases (%u overflow, %u zero), %u coefficient indices; xyz, alias/padding and all GTE registers captured\n",
           sizeof(void*), cases, negative, zero, coverage);
    return 0;
}
