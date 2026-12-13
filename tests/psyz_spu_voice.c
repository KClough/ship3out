/* Independent SDK frontend oracle: execute retail MIPS, never bind these
 * routines to G. Both frontends use the existing SPU DSP; PCM equality here
 * is NOT independent DSP or physical PlayStation evidence. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wipe/spu.h"
#include "wipe/pal.h"
#include "wipe/gpu.h"
#include <libspu.h>
#include "libspu_private.h"
#include "pal.h"
enum { KEY_ON_EMPTY = SPU_ON_ENV_OFF, KEY_OFF_RELEASE = SPU_OFF_ENV_ON };

#define BASE 0x1f801c00u
#define RETURN_PC 0x80001000u
#define ATTR 0x801e0000u
#define BLOCKS 0x801e0100u
#define FRAMES 512

enum { ATTR_OP, KEY_OP, STATUS_OP, SEND_OP, REVERB_OP };
typedef struct {
    unsigned op;
    int32_t mode;
    uint32_t bits;
    uint32_t words[16]; /* Explicit console ABI words, NOT a host structure. */
} Step;
typedef struct {
    Step steps[4];
    unsigned count;
    unsigned deferred, allocation, reserved, playing, pcm;
    uint32_t keys, reverb_start;
    int32_t expected_status;
} Case;

static unsigned cases;
static FILE *output;
static bool observing;
static uint64_t origin;
static SPU_MALLOC *blocks;

static void emit32(uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((value >> (i * 8)) & 255u, output) != EOF);
}

static void bus_event(bool write, uint32_t address, uint32_t value, uint64_t ticks)
{
    if (!observing || address < BASE || address >= BASE + 0x200) return;
    emit32(write);
    emit32((uint32_t)(ticks - origin));
    emit32(address);
    emit32(value);
}

uint16_t __real_spu_read_reg(uint32_t);
void __real_spu_write_reg(uint32_t, uint16_t);
uint16_t __wrap_spu_read_reg(uint32_t address)
{
    uint16_t value = __real_spu_read_reg(address);
    bus_event(false, address, value, ship_psyz_clock()->ticks);
    return value;
}
void __wrap_spu_write_reg(uint32_t address, uint16_t value)
{
    bus_event(true, address, value, ship_psyz_clock()->ticks);
    __real_spu_write_reg(address, value);
}

static void setup(const Case *c)
{
    const uint32_t malloc_words[6] = {
        c->allocation == 2 ? 0x80001000u : 0x1000u, 0x1000u,
        0x3000u, 0x1000u, 0x40004000u, 0x7c000u
    };
    spu_reset();
    spu_write_reg(BASE + 0x180, 0x3fff);
    spu_write_reg(BASE + 0x182, 0x3fff);
    spu_write_reg(BASE + 0x198, 0x5aa5);
    spu_write_reg(BASE + 0x19a, 0x35);
    spu_write_reg(BASE + 0x1aa, 0xc080);
    for (unsigned i = 0; i < 24; ++i) {
        spu_write_reg(BASE + i * 16, 0x2345);
        spu_write_reg(BASE + i * 16 + 2, 0x1234);
        spu_write_reg(BASE + i * 16 + 4, 0x1000);
        spu_write_reg(BASE + i * 16 + 6, 0x200);
        spu_write_reg(BASE + i * 16 + 8, 0x1234);
        spu_write_reg(BASE + i * 16 + 10, 0x5678);
        spu_write_reg(BASE + i * 16 + 14, 0x200);
    }
    ship_psyz_clock_reset();
    _spu_keystat = (int32_t)c->keys;
    _spu_env = (int32_t)c->deferred;
    _spu_RQvoice = (int32_t)c->keys;
    _spu_RQmask = 0x10;
    _spu_rev_flag = 1;
    _spu_rev_reserve_wa = (int32_t)c->reserved;
    _spu_rev_offsetaddr = (int32_t)c->reverb_start;
    _spu_mem_mode_plus = 3;
    _spu_memList = c->allocation ? blocks : NULL;
    for (unsigned i = 0; i < 3; ++i) {
        blocks[i].addr = malloc_words[i * 2];
        blocks[i].size = malloc_words[i * 2 + 1];
    }
    for (unsigned i = 0; i < 24; ++i)
        _spu_voice_centerNote[i] = 0xc000;
    for (unsigned i = 0; i < 5; ++i) {
        uint32_t word = 0x005500aau ^ (i * 0x110011u);
        _spu_RQ[i * 2] = (uint16_t)word;
        _spu_RQ[i * 2 + 1] = (uint16_t)(word >> 16);
    }
    const uint8_t adpcm[16] = {
        0x04, 0x03, 0x12, 0x43, 0x65, 0x87, 0xa9, 0xcb,
        0xed, 0x0f, 0x21, 0x43, 0x65, 0x87, 0xa9, 0xcb
    };
    spu_write_ram(0x1000, adpcm, sizeof adpcm);
    if (c->playing) {
        spu_write_reg(BASE + 8, 0);
        spu_write_reg(BASE + 10, 0);
        spu_write_reg(BASE + 0x188, 1);
        spu_run(FRAMES);
        int16_t discarded[FRAMES * 2];
        assert(spu_take(discarded, FRAMES) == FRAMES);
    }
}

static SpuVoiceAttr decode_attr(const uint32_t w[16])
{
    SpuVoiceAttr a = {0};
    a.voice = w[0]; a.mask = w[1];
    a.volume.left = (int16_t)w[2]; a.volume.right = (int16_t)(w[2] >> 16);
    a.volmode.left = (int16_t)w[3]; a.volmode.right = (int16_t)(w[3] >> 16);
    a.volumex.left = (int16_t)w[4]; a.volumex.right = (int16_t)(w[4] >> 16);
    a.pitch = (uint16_t)w[5]; a.note = (uint16_t)(w[5] >> 16);
    a.sample_note = (uint16_t)w[6]; a.envx = (int16_t)(w[6] >> 16);
    a.addr = w[7]; a.loop_addr = w[8];
    a.a_mode = (int32_t)w[9]; a.s_mode = (int32_t)w[10]; a.r_mode = (int32_t)w[11];
    a.ar = (uint16_t)w[12]; a.dr = (uint16_t)(w[12] >> 16);
    a.sr = (uint16_t)w[13]; a.rr = (uint16_t)(w[13] >> 16);
    a.sl = (uint16_t)w[14]; a.adsr1 = (uint16_t)(w[14] >> 16);
    a.adsr2 = (uint16_t)w[15];
    return a;
}

static uint32_t invoke(const Step *s)
{
    SpuVoiceAttr a = decode_attr(s->words);
    uint8_t before[sizeof a];
    memcpy(before, &a, sizeof a);
    uint32_t result = 0;
    switch (s->op) {
    case ATTR_OP: SpuSetVoiceAttr(&a); break;
    case KEY_OP: SpuSetKey(s->mode, s->bits); break;
    case STATUS_OP: result = (uint32_t)SpuGetKeyStatus(s->bits); break;
    case SEND_OP: result = (uint32_t)SpuSetReverbVoice(s->mode, s->bits); break;
    case REVERB_OP: result = (uint32_t)SpuSetReverb(s->mode); break;
    default: abort();
    }
    assert(memcmp(&a, before, sizeof a) == 0);
    return result;
}

static void snapshot(void)
{
    for (unsigned i = 0; i < 256; ++i)
        emit32(spu_read_reg(BASE + i * 2));
    emit32((uint32_t)_spu_keystat); emit32((uint32_t)_spu_RQvoice);
    emit32((uint32_t)_spu_RQmask); emit32((uint32_t)_spu_rev_flag);
    for (unsigned i = 0; i < 5; ++i)
        emit32(_spu_RQ[i * 2] | ((uint32_t)_spu_RQ[i * 2 + 1] << 16));
    for (unsigned i = 0; i < 12; ++i)
        emit32(_spu_voice_centerNote[i * 2] | ((uint32_t)_spu_voice_centerNote[i * 2 + 1] << 16));
}

static void run(const Case *c)
{
    setup(c);
    emit32(cases++);
    for (unsigned i = 0; i < c->count; ++i) {
        const uint64_t before = ship_psyz_clock()->ticks;
        origin = before;
        observing = c->steps[i].op <= STATUS_OP;
        uint32_t result = invoke(&c->steps[i]);
        observing = false;
        if (c->steps[i].op <= STATUS_OP) {
            emit32((uint32_t)(ship_psyz_clock()->ticks - before));
        }
        if (c->steps[i].op == STATUS_OP)
            assert(result == (uint32_t)c->expected_status);
        emit32(result);
        snapshot();
    }
    if (c->pcm) {
        int16_t pcm[FRAMES * 2];
        spu_run(FRAMES);
        assert(spu_take(pcm, FRAMES) == FRAMES);
        bool audible = false;
        for (unsigned i = 0; i < FRAMES * 2; ++i) {
            audible |= pcm[i] != 0;
            emit32((uint16_t)pcm[i]);
        }
        assert(audible);
        snapshot();
    }
}

static Step attr_step(uint32_t mask, uint32_t voices)
{
    Step s = {.op = ATTR_OP};
    const uint32_t words[16] = {
        voices, mask, 0x4567edcc, 0x00070001, 0, 0xc0201123, 0xc000,
        0x1003, 0x1027, 5, 7, 7, 0x001f00ff, 0x003f00ff,
        0xa55a003f, 0x5aa5
    };
    memcpy(s.words, words, sizeof words);
    return s;
}

static uint64_t fixture_ticks(void)
{
    return ship_psyz_clock()->ticks;
}

static void advance(uint64_t ticks)
{
    ship_psyz_advance_to(ticks);
}

/* Exercise actual SDK calls, not replayed register writes. All 768 sample
 * phases plus PAL-boundary placements expose collapsed writes and the
 * two-sample replacement latch in a single-voice key-off burst. */
static void timed_audio(void)
{
    const Case initial = {0};
    setup(&initial);
    gpu_gp1(0x08000009); /* PAL on both audio clocks. */
    for (unsigned v = 0; v < 24; ++v) {
        spu_write_reg(BASE + v * 16 + 8, 0);
        spu_write_reg(BASE + v * 16 + 10, 0);
    }
    ship_psyz_audio_start(spu_run);
    advance(0);
    bool audible = false;
    for (unsigned phase = 0; phase < 780; ++phase) {
        uint64_t start;
        if (phase < 768) {
            start = (uint64_t)(phase + 1) * 16384 + phase;
        } else {
            static const int offsets[] = {-600, -40, -1, 0, 1, 600};
            start = (uint64_t)(phase - 768 + 20) * PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN;
            start = (uint64_t)((int64_t)start + offsets[(phase - 768) % 6]);
        }
        advance(start);
        Step attr = attr_step(0x60093, 0x800001);
        attr.words[2] = 0x3fff3fff;
        attr.words[5] = 0x0800 + (phase & 0xff);
        attr.words[7] = 0x1000;
        attr.words[14] = attr.words[15] = 0;
        invoke(&attr);
        Step key = {.op = KEY_OP, .mode = 1, .bits = 0x800001};
        invoke(&key);
        advance(start + 6144);
        key.mode = 0;
        for (unsigned v = 0; v < 24; ++v) {
            key.bits = 1u << v;
            invoke(&key);
            /* Explicit caller stimulus: jal pair plus loop bookkeeping. */
            advance(fixture_ticks() + 17);
        }
        Step status = {.op = STATUS_OP, .bits = 1};
        emit32(invoke(&status));
        status.bits = 0x800000;
        emit32(invoke(&status));
        advance(start + 14000);
        int16_t pcm[2048];
        size_t frames;
        while ((frames = spu_take(pcm, 1024)) != 0) {
            emit32((uint32_t)frames);
            for (size_t i = 0; i < frames * 2; ++i) {
                audible |= pcm[i] != 0;
                emit32((uint16_t)pcm[i]);
            }
        }
        emit32(0);
        snapshot();
        ++cases;
    }
    assert(audible);
}

int main(int argc, char **argv)
{
    assert(argc == 2 || (argc == 3 && strcmp(argv[2], "timed") == 0));
    output = fopen(argv[1], "wb");
    assert(output);
    blocks = malloc(3 * sizeof *blocks);
    assert(blocks);
    if (sizeof(void *) > 4)
        assert((uintptr_t)blocks > UINT32_MAX); /* fixture only, never runtime */
    if (argc == 3) {
        timed_audio();
        goto finish;
    }
    const uint32_t voices[] = {0, 1, 0x8000, 0x10000, 0x800000, 0x818001, 0xffffffff};
    for (unsigned bit = 0; bit < 20; ++bit) {
        uint32_t mask = bit == 19 ? 0 : 1u << bit;
        for (unsigned v = 0; v < sizeof voices / sizeof voices[0]; ++v) {
            Case c = {.count = 1};
            c.steps[0] = attr_step(mask, voices[v]);
            run(&c);
        }
    }
    for (int mode = -1; mode <= 8; ++mode) {
        Case c = {.count = 1};
        c.steps[0] = attr_step(0x1f, 0x800001);
        c.steps[0].words[3] = (uint16_t)mode | ((uint32_t)(uint16_t)mode << 16);
        run(&c);
    }
    for (unsigned note = 0; note < 256; ++note) {
        Case c = {.count = 2};
        c.steps[0] = attr_step(0x40, 1);
        c.steps[0].words[6] = 0xc031;
        c.steps[1] = attr_step(0x20, 1);
        c.steps[1].words[5] = ((note << 8) | (note & 127)) << 16;
        run(&c);
    }
    for (unsigned fine = 0; fine < 256; ++fine) {
        Case c = {.count = 2};
        c.steps[0] = attr_step(0x40, 1);
        c.steps[0].words[6] = 0xc031;
        c.steps[1] = attr_step(0x20, 1);
        c.steps[1].words[5] = (0xc000u | fine) << 16;
        run(&c);
    }
    const uint32_t addresses[] = {
        0, 1, 7, 8, 0x7ffff, 0x80000, 0x7fffffff, 0xfffffff8, 0xfffffffc, 0xffffffff
    };
    for (unsigned i = 0; i < sizeof addresses / sizeof addresses[0]; ++i) {
        Case c = {.count = 1};
        c.steps[0] = attr_step(0x10080, 0x818001);
        c.steps[0].words[7] = addresses[i];
        c.steps[0].words[8] = addresses[i] ^ 7u;
        run(&c);
    }
    for (int mode = -1; mode <= 8; ++mode) {
        Case c = {.count = 1};
        c.steps[0] = attr_step(0x7ff00, 0x818001);
        c.steps[0].words[9] = c.steps[0].words[10] = c.steps[0].words[11] = (uint32_t)mode;
        run(&c);
    }
    for (unsigned deferred = 0; deferred < 2; ++deferred) {
        for (int mode = -1; mode < 3; ++mode) {
            for (unsigned v = 0; v < sizeof voices / sizeof voices[0]; ++v) {
                Case c = {.count = 3, .deferred = deferred, .keys = 0xa5005a};
                c.steps[0] = (Step){.op = KEY_OP, .mode = mode, .bits = voices[v]};
                c.steps[1] = (Step){.op = KEY_OP, .mode = !mode, .bits = 0x810001};
                c.steps[2] = (Step){.op = SEND_OP, .mode = mode, .bits = voices[v]};
                run(&c);
            }
        }
    }
    for (unsigned playing = 0; playing < 2; ++playing) {
        for (unsigned key = 0; key < 2; ++key) {
            for (unsigned v = 0; v < sizeof voices / sizeof voices[0]; ++v) {
                Case c = {.count = 1, .playing = playing, .keys = key};
                if (!(voices[v] & 0xffffffu))
                    c.expected_status = -1;
                else if (voices[v] & 1u)
                    c.expected_status = playing ? (key ? 1 : KEY_OFF_RELEASE) :
                                                  (key ? KEY_ON_EMPTY : 0);
                c.steps[0] = (Step){.op = STATUS_OP, .bits = voices[v]};
                run(&c);
            }
        }
    }
    const uint32_t starts[] = {0x1ff, 0x200, 0x3ff, 0x400, 0x5ff, 0x600, 0x7ff, 0x800, 0x10000};
    for (unsigned allocation = 0; allocation < 3; ++allocation) {
        for (unsigned reserved = 0; reserved < 2; ++reserved) {
            for (unsigned i = 0; i < sizeof starts / sizeof starts[0]; ++i) {
                Case c = {.count = 3, .allocation = allocation, .reserved = reserved, .reverb_start = starts[i]};
                c.steps[0] = (Step){.op = REVERB_OP, .mode = 0};
                c.steps[1] = (Step){.op = REVERB_OP, .mode = 1};
                c.steps[2] = (Step){.op = REVERB_OP, .mode = -1};
                run(&c);
            }
        }
    }
    Case audible = {.count = 4, .pcm = 1, .expected_status = KEY_ON_EMPTY};
    audible.steps[0] = attr_step(0x60093, 1);
    audible.steps[0].words[2] = 0x3fff3fff;
    audible.steps[0].words[5] = 0x1000;
    audible.steps[0].words[7] = 0x1000;
    audible.steps[0].words[14] = 0;
    audible.steps[0].words[15] = 0;
    audible.steps[1] = (Step){.op = SEND_OP, .mode = 1, .bits = 1};
    audible.steps[2] = (Step){.op = KEY_OP, .mode = 1, .bits = 1};
    audible.steps[3] = (Step){.op = STATUS_OP, .bits = 1};
    run(&audible);
finish:
    assert(fclose(output) == 0);
    free(blocks);
    fprintf(stderr, "spu voice: %u cases; real register/shadow/envelope and audible PCM comparisons\n", cases);
    return 0;
}
