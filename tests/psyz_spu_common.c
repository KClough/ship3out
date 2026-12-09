/*
 * Independent SpuSetCommonAttr fixture.
 *
 * The reference build executes the retail entry 0x80165c20 from the original
 * EXE with no native binding for it. The native build calls shared portable
 * C linked to the same real SPU register backend. Both emit actual bus times,
 * elapsed work and independently seeded register/PCM observations.
 *
 * src/spu.c has no CD or external audio input (its capture channels are
 * silent).  The CD/ext cases below therefore verify register/control parity,
 * not audible CD/ext support.
 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "wipe/spu.h"
#include "wipe/gpu.h"
#include "wipe/pal.h"

#include <libspu.h>
#include "pal.h"
#define FIXTURE_MODE "native"

#define SPU_BASE 0x1F801C00u
#define REG_COUNT 256u
#define ATTR_ADDR 0x801E0000u
#define RETURN_ADDR 0x80001000u
#define RETAIL_SET_COMMON_ATTR 0x80165C20u

#define VOICE_FRAMES 10u

static FILE *trace_output;
static bool tracing;
static uint64_t origin;

static void emit_word(uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((uint8_t)(value >> (8u * i)), trace_output) != EOF);
}

static void bus(bool write, uint64_t ticks, uint32_t address, uint16_t value)
{
    if (!tracing) return;
    emit_word(write);
    emit_word((uint32_t)(ticks - origin));
    emit_word(address);
    emit_word(value);
}

uint16_t __real_spu_read_reg(uint32_t address);
void __real_spu_write_reg(uint32_t address, uint16_t value);
uint16_t __wrap_spu_read_reg(uint32_t address)
{
    uint16_t value = __real_spu_read_reg(address);
    bus(false, ship_psyz_clock()->ticks, address, value);
    return value;
}
void __wrap_spu_write_reg(uint32_t address, uint16_t value)
{
    bus(true, ship_psyz_clock()->ticks, address, value);
    __real_spu_write_reg(address, value);
}

enum {
    MVOLL = 1u << 0,
    MVOLR = 1u << 1,
    MVOLMODEL = 1u << 2,
    MVOLMODER = 1u << 3,
    RVOLL = 1u << 4,
    RVOLR = 1u << 5,
    CDVOLL = 1u << 6,
    CDVOLR = 1u << 7,
    CDREV = 1u << 8,
    CDMIX = 1u << 9,
    EXTVOLL = 1u << 10,
    EXTVOLR = 1u << 11,
    EXTREV = 1u << 12,
    EXTMIX = 1u << 13,
};

typedef struct {
    const char *name;
    uint32_t mask;
    int16_t mvol_l, mvol_r;
    int16_t mode_l, mode_r;
    int16_t cd_l, cd_r;
    int cd_rev, cd_mix;
    int16_t ext_l, ext_r;
    int ext_rev, ext_mix;
    uint16_t spucnt;
    int16_t voice_pre_l, voice_pre_r;
} Case;

static const Case cases[] = {
    {"all-fields", 0,
     200, -5, 1, 3,
     -0x1234, 0x2345, 1, 0,
     0x3456, -0x4567, 0, 1,
     0x8000, 0, 0},
    {"mvol-left-direct", MVOLL,
     0x1234, 0x2222, 7, 7,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-right-without-mode", MVOLR,
     0x1111, -2, 7, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-right-mode-without-volume", MVOLMODER,
     0x1234, 0x2222, 0, 1,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-right-linear-incN-clamp-high", MVOLR | MVOLMODER,
     0x1111, 200, 0, 1,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-mode-without-volume", MVOLMODEL,
     0x1234, 0x2222, 1, 2,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-linear-incN-clamp-high", MVOLL | MVOLMODEL,
     200, 0, 1, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-linear-decN-clamp-low", MVOLL | MVOLMODEL,
     -5, 0, 3, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-direct-explicit", MVOLL | MVOLMODEL,
     0x2345, 0, 0, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-linear-incR", MVOLL | MVOLMODEL,
     100, 0, 2, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-linear-decR", MVOLL | MVOLMODEL,
     100, 0, 4, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-exp-incN", MVOLL | MVOLMODEL,
     100, 0, 5, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-exp-incR", MVOLL | MVOLMODEL,
     100, 0, 6, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-exp-dec", MVOLL | MVOLMODEL,
     100, 0, 7, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-invalid-mode-direct", MVOLL | MVOLMODEL,
     0x2345, 0, 8, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"mvol-negative-mode-direct", MVOLL | MVOLMODEL,
     0x2345, 0, -1, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"cd-volumes", CDVOLL | CDVOLR,
     0, 0, 0, 0,
     -1, 0x1234, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"cd-control-set", CDREV | CDMIX,
     0, 0, 0, 0,
     0, 0, 1, 1,
     0, 0, 0, 0,
     0x8000, 0, 0},
    {"cd-control-clear", CDREV | CDMIX,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x800F, 0, 0},
    {"ext-control-set", EXTREV | EXTMIX,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0, 0, 1, 1,
     0x8000, 0, 0},
    {"ext-control-clear", EXTREV | EXTMIX,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x800F, 0, 0},
    {"disjoint-fields", MVOLL | CDVOLR | EXTMIX,
     0x2222, 0, 0, 0,
     0, 0x3333, 0, 0,
     0, 0, 0, 1,
     0x8001, 0, 0},
    {"reverb-mask-bits-ignored", RVOLL | RVOLR,
     0x1234, 0x2345, 1, 2,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"unknown-mask-bit", 1u << 31,
     0x1234, 0x2345, 1, 2,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8001, 0, 0},
    {"all-known-mask", 0x3FFFu,
     100, 100, 1, 2,
     0x1111, 0x2222, 1, 1,
     0x3333, 0x4444, 1, 1,
     0x8000, 0, 0},
    {"all-ones-mask", 0xFFFFFFFFu,
     100, 100, 1, 2,
     0x1111, 0x2222, 1, 1,
     0x3333, 0x4444, 1, 1,
     0x8000, 0, 0},
};

static const Case voice_cases[] = {
    {"voice-direct-max", MVOLL | MVOLR | MVOLMODEL | MVOLMODER,
     0x3FFF, 0x3FFF, 0, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8000, 0, 0},
    {"voice-direct-zero", MVOLL | MVOLR | MVOLMODEL | MVOLMODER,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8000, 0, 0},
    {"voice-linear-incN", MVOLL | MVOLR | MVOLMODEL | MVOLMODER,
     0x0010, 0x0010, 1, 1,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8000, 0, 0},
    {"voice-linear-decN", MVOLL | MVOLR | MVOLMODEL | MVOLMODER,
     0x0010, 0x0010, 3, 3,
     0, 0, 0, 0,
     0, 0, 0, 0,
     0x8000, 0x3FFF, 0x3FFF},
};

static void prefill(const Case *c)
{
    /* Keep SPUCNT out of the generic pattern so its enable/mute transition
     * is the explicit case value, not an accidental voice force-off. */
    for (unsigned i = 0; i < REG_COUNT; ++i) {
        if (i == 0xD5) continue;
        spu_write_reg(SPU_BASE + i * 2, (uint16_t)(0x1000u + i * 0x37u));
    }
    spu_write_reg(SPU_BASE + 0xD5 * 2, c->spucnt);
}

static void capture(uint16_t regs[REG_COUNT])
{
    for (unsigned i = 0; i < REG_COUNT; ++i)
        regs[i] = spu_read_reg(SPU_BASE + i * 2);
}

static void voice_setup(const Case *c)
{
    static const uint8_t block[16] = {
        0x00, 0x03, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
        0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
    };

    spu_reset();
    spu_write_ram(0x1000, block, sizeof block);

    spu_write_reg(SPU_BASE + 0x00, 0x3FFF); /* voice 0 volume left */
    spu_write_reg(SPU_BASE + 0x02, 0x3FFF); /* voice 0 volume right */
    spu_write_reg(SPU_BASE + 0x04, 0x1000); /* one sample per output frame */
    spu_write_reg(SPU_BASE + 0x06, 0x0200); /* ADPCM block at RAM 0x1000 */
    spu_write_reg(SPU_BASE + 0x08, 0x0000); /* attack rate 0 */
    spu_write_reg(SPU_BASE + 0x0A, 0x0000);
    spu_write_reg(SPU_BASE + 0x0E, 0x0200); /* repeat address */
    spu_write_reg(SPU_BASE + 0x188, 0x0001); /* key on voice 0 */
    spu_write_reg(SPU_BASE + 0x1AA, 0xC000); /* SPU enable and output unmute */
    spu_write_reg(SPU_BASE + 0x180, (uint16_t)c->voice_pre_l);
    spu_write_reg(SPU_BASE + 0x182, (uint16_t)c->voice_pre_r);
}

static void voice_frames(int16_t pcm[VOICE_FRAMES * 2])
{
    spu_run(VOICE_FRAMES);
    assert(spu_take(pcm, VOICE_FRAMES) == VOICE_FRAMES);
}

static SpuCommonAttr make_attr(const Case *c)
{
    SpuCommonAttr attr;
    memset(&attr, 0, sizeof attr);
    attr.mask = c->mask;
    attr.mvol.left = c->mvol_l;
    attr.mvol.right = c->mvol_r;
    attr.mvolmode.left = c->mode_l;
    attr.mvolmode.right = c->mode_r;
    attr.cd.volume.left = c->cd_l;
    attr.cd.volume.right = c->cd_r;
    attr.cd.reverb = c->cd_rev;
    attr.cd.mix = c->cd_mix;
    attr.ext.volume.left = c->ext_l;
    attr.ext.volume.right = c->ext_r;
    attr.ext.reverb = c->ext_rev;
    attr.ext.mix = c->ext_mix;
    return attr;
}

static void native_case(const Case *c, uint16_t regs[REG_COUNT])
{
    ship_psyz_clock_reset();
    spu_reset();
    prefill(c);
    SpuCommonAttr attr = make_attr(c);
    SpuCommonAttr before = attr;
    origin = ship_psyz_clock()->ticks;
    tracing = true;
    SpuSetCommonAttr(&attr);
    tracing = false;
    emit_word(2); emit_word((uint32_t)(ship_psyz_clock()->ticks - origin));
    assert(memcmp(&before, &attr, sizeof attr) == 0);
    capture(regs);
}

static void native_voice(const Case *c, int16_t pcm[VOICE_FRAMES * 2])
{
    ship_psyz_clock_reset();
    voice_setup(c);
    SpuCommonAttr attr = make_attr(c);
    SpuCommonAttr before = attr;
    origin = ship_psyz_clock()->ticks;
    tracing = true;
    SpuSetCommonAttr(&attr);
    tracing = false;
    emit_word(2); emit_word((uint32_t)(ship_psyz_clock()->ticks - origin));
    assert(memcmp(&before, &attr, sizeof attr) == 0);
    voice_frames(pcm);
}

static void timed_cases(void)
{
    bool audible = false;
    ship_psyz_clock_reset();
    ship_psyz_audio_start(spu_run);
    gpu_gp1(0x08000009);
    const uint64_t pal_base = UINT64_C(769) * 196608u *
        PSX_FRAME_PAL_DEN / PSX_FRAME_PAL_NUM + 2u;
    for (unsigned i = 0; i < 768u + 161u; ++i) {
        uint64_t start = i < 768 ? (uint64_t)(i + 1u) * 196608u + i :
            (pal_base + i - 768u) * PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN - (i - 768u);
        const Case *c = &voice_cases[i % (sizeof voice_cases / sizeof *voice_cases)];
        voice_setup(c);
        ship_psyz_advance_to(start - 12288);
        /* Re-seed the DSP without resetting either independently run clock. */
        voice_setup(c);
        ship_psyz_advance_to(start);
        int16_t pcm[2048];
        while (spu_take(pcm, 1024)) {}
        emit_word(i);
        SpuCommonAttr attr = make_attr(c), before = attr;
        origin = ship_psyz_clock()->ticks;
        tracing = true;
        SpuSetCommonAttr(&attr);
        tracing = false;
        emit_word(2); emit_word((uint32_t)(ship_psyz_clock()->ticks - origin));
        assert(memcmp(&before, &attr, sizeof attr) == 0);
        ship_psyz_advance_to(ship_psyz_clock()->ticks + 12288);
        size_t frames;
        while ((frames = spu_take(pcm, 1024)) != 0) {
            emit_word((uint32_t)frames);
            for (size_t j = 0; j < frames * 2; ++j) {
                audible |= pcm[j] != 0;
                emit_word((uint16_t)pcm[j]);
            }
        }
        emit_word(0);
        uint16_t regs[REG_COUNT];
        capture(regs);
        for (unsigned j = 0; j < REG_COUNT; ++j) emit_word(regs[j]);
    }
    assert(audible);
    fprintf(stderr, "spu-common: 768 sample phases and 161 PAL placements captured\n");
}

static void emit_regs(FILE *out, const uint16_t regs[REG_COUNT])
{
    for (unsigned i = 0; i < REG_COUNT; ++i) {
        assert(fputc(regs[i] & 0xFF, out) != EOF);
        assert(fputc(regs[i] >> 8, out) != EOF);
    }
}

static void emit_pcm(FILE *out, const int16_t pcm[VOICE_FRAMES * 2])
{
    for (unsigned i = 0; i < VOICE_FRAMES * 2; ++i) {
        uint16_t value = (uint16_t)pcm[i];
        assert(fputc(value & 0xFF, out) != EOF);
        assert(fputc(value >> 8, out) != EOF);
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2 || (argc == 3 && strcmp(argv[2], "timed") == 0));

    FILE *out = fopen(argv[1], "wb");
    assert(out);
    trace_output = out;
    if (argc == 3) {
        timed_cases();
        assert(fclose(out) == 0);
        return 0;
    }

    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        uint16_t regs[REG_COUNT];
        native_case(&cases[i], regs);
        emit_regs(out, regs);
    }

    int16_t voice_pcm[sizeof voice_cases / sizeof *voice_cases][VOICE_FRAMES * 2];
    for (unsigned i = 0; i < sizeof voice_cases / sizeof *voice_cases; ++i) {
        int16_t *pcm = voice_pcm[i];
        native_voice(&voice_cases[i], pcm);
        emit_pcm(out, pcm);
    }

    bool audible = false;
    for (unsigned i = 0; i < VOICE_FRAMES * 2; ++i) {
        audible |= voice_pcm[0][i] != 0;
        assert(voice_pcm[1][i] == 0); /* direct master mute */
    }
    assert(audible); /* the unmuted maximum-volume voice must reach PCM */
    assert(memcmp(voice_pcm[2], voice_pcm[3], sizeof voice_pcm[2]) != 0);

    assert(fclose(out) == 0);
    printf("spu-common %s: %zu register cases, %zu voice cases\n",
           FIXTURE_MODE, sizeof cases / sizeof *cases,
           sizeof voice_cases / sizeof *voice_cases);
    return 0;
}
