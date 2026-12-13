/* G's SPU sample production against recorded retail-timed captures: the
 * same timestamped register writes and per-field callback writes must mint
 * identical PCM and leave identical SPU state. Writes land just before and
 * after field and sample boundaries, inside the two-sample key latch, and as
 * a 24-voice single-key-off burst with the measured retail spacing. */
#include "wipe/pal.h"
#include "wipe/gpu.h"
#include "wipe/spu.h"
#include "pal.h"
#include <libetc.h>
#include <libgpu.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define FIELDS 48u
#define SPU 0x1f801c00u

typedef struct { uint64_t tick; uint16_t reg, value; } Write;

static FILE *out;

static uint64_t Boundary(uint64_t field)
{
    return field * PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN;
}

static void Advance(uint64_t tick) { ship_psyz_advance_to(tick); }

static void Store(uint16_t reg, uint16_t value) { spu_write_reg(SPU + reg, value); }

static void OnField(void)
{
    Store(0x24, (uint16_t)(0x0800 + (ship_psyz_clock()->fields & 0xff) * 4));
}

static uint64_t counted;
static void Count(unsigned frames) { counted += frames; }

/* Stereo frames of PAL field k, the window's independent closed form. */
static uint64_t FieldFrames(uint64_t k)
{
    const uint64_t unit = 768 * PSX_FRAME_PAL_DEN;
    return (k + 1) * PSX_FRAME_PAL_NUM / unit - k * PSX_FRAME_PAL_NUM / unit;
}

/* Anchoring: before the first field, at a boundary and mid-field. A late
 * start mints nothing retroactively; whole fields then mint exactly. */
static void CheckAnchors(void)
{
    ship_psyz_clock_reset();
    counted = 0;
    ship_psyz_audio_start(Count);
    ship_psyz_advance_to(0);
    assert(counted == 0);
    ship_psyz_advance_to(Boundary(4000));
    uint64_t want = 0;
    for (uint64_t k = 0; k < 4000; ++k) want += FieldFrames(k);
    assert(counted == want);

    ship_psyz_advance_to(Boundary(4000) + 200000);
    counted = 0;
    ship_psyz_audio_start(Count);
    assert(counted == 0);
    ship_psyz_advance_to(Boundary(4001));
    uint64_t partial = counted;
    assert(partial > 0 && partial < FieldFrames(0));
    ship_psyz_advance_to(Boundary(4003));
    assert(counted == partial + FieldFrames(1) + FieldFrames(2));

    ship_psyz_audio_start(NULL);
    counted = 0;
    ship_psyz_advance_to(Boundary(4010));
    assert(counted == 0);
}

static void Drain(void)
{
    int16_t pcm[2 * 1024];
    uint32_t total = (uint32_t)spu_queued();
    assert(fwrite(&total, sizeof total, 1, out) == 1);
    size_t n;
    while ((n = spu_take(pcm, 1024)) != 0) {
        assert(fwrite(pcm, sizeof *pcm * 2, n, out) == n);
        total -= (uint32_t)n;
    }
    assert(total == 0);
}

static uint32_t rng = 0x2468aceu;
static uint32_t Next(void)
{
    rng = rng * 1103515245u + 12345u;
    return rng >> 8;
}

static int ByTick(const void *a, const void *b)
{
    const Write *x = a, *y = b;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    return x < y ? -1 : x > y;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    out = fopen(argv[1], "wb");
    assert(out);
    CheckAnchors();
    ship_psyz_clock_reset();
    ResetGraph(0);
    assert(VSyncCallback(OnField) == 0);
    ship_psyz_audio_start(spu_run);
    spu_reset();
    /* Two-block looping ADPCM voices: loop start, then end+repeat. */
    uint8_t blocks[64] = {0};
    for (unsigned b = 0; b < 4; ++b) {
        blocks[b * 16] = (uint8_t)(b & 1 ? 0x12 : 0x03);
        blocks[b * 16 + 1] = b & 1 ? 3 : 4;
        for (unsigned i = 2; i < 16; ++i) blocks[b * 16 + i] = (uint8_t)(i * 37 + b * 91);
    }
    spu_write_ram(0x1000, blocks, sizeof blocks);

    gpu_gp1(0x08000009);
    Advance(0);

    static const uint16_t setup[][2] = {
        {0x1aa, 0xc000}, {0x180, 0x3fff}, {0x182, 0x3fff},
        {0x00, 0x3fff}, {0x02, 0x3fff}, {0x04, 0x1000}, {0x06, 0x0200}, {0x08, 0x000f}, {0x0a, 0x0005},
        {0x10, 0x2000}, {0x12, 0x1000}, {0x14, 0x0800}, {0x16, 0x0204}, {0x08 + 0x10, 0x000f}, {0x0a + 0x10, 0x0008},
        {0x20, 0x1800}, {0x22, 0x3000}, {0x26, 0x0200}, {0x08 + 0x20, 0x000f}, {0x0a + 0x20, 0x0003},
    };
    for (unsigned i = 0; i < sizeof setup / sizeof *setup; ++i) Store(setup[i][0], setup[i][1]);

    enum { RANDOM = 300, EDGES = 3 * 16, BURST = 48, MAX = RANDOM + EDGES + BURST + 2 };
    static Write writes[MAX];
    unsigned count = 0;
    writes[count++] = (Write){Boundary(1) + 1234, 0x188, 0x0007};
    for (unsigned k = 2; k < FIELDS; k += 3)
        for (int d = -1; d <= 1; ++d)
            writes[count++] = (Write){Boundary(k) + (uint64_t)(int64_t)d, 0x14, (uint16_t)(0x400 + k * 64 + d)};
    /* 80120e04's single-voice key-offs: 42 ticks apart, halves 14/15 in. */
    uint64_t burst = Boundary(12) + 5000;
    for (unsigned v = 0; v < 24; ++v) {
        writes[count++] = (Write){burst + v * 42 + 14, 0x18c, (uint16_t)(1u << v)};
        writes[count++] = (Write){burst + v * 42 + 15, 0x18e, (uint16_t)((1u << v) >> 16)};
    }
    writes[count++] = (Write){Boundary(14) + 77, 0x188, 0x0007};
    static const uint16_t regs[] = {0x04, 0x14, 0x00, 0x180, 0x188, 0x18c};
    while (count < MAX) {
        uint16_t reg = regs[Next() % (sizeof regs / sizeof *regs)];
        uint16_t value = reg == 0x188 || reg == 0x18c ? (uint16_t)(Next() & 7)
                       : reg == 0x04 || reg == 0x14 ? (uint16_t)(0x200 + Next() % 0x3e00)
                       : (uint16_t)(Next() & 0x3fff);
        writes[count++] = (Write){Boundary(1) + Next() % (Boundary(FIELDS) - Boundary(1)), reg, value};
    }
    qsort(writes, count, sizeof *writes, ByTick);

    for (unsigned i = 0; i < count; ++i) {
        Advance(writes[i].tick);
        Store(writes[i].reg, writes[i].value);
        Drain();
    }
    Advance(Boundary(FIELDS) + 10);
    Drain();
    size_t size = spu_state_size();
    uint8_t *state = malloc(size);
    assert(state);
    spu_state_save(state);
    assert(fwrite(state, size, 1, out) == 1);
    free(state);
    assert(fclose(out) == 0);
    printf("audio clock: pointers=%zu; %u timed writes, %u fields of per-field writes\n",
           sizeof(void *), count, FIELDS + 1);
    return 0;
}
