/* Unchanged retail SDK instructions versus shared native C. Each machine
 * starts from the same explicit inputs and retires its own work. No reference
 * state, result, elapsed time or callback decision enters the native run. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "wipe/gpu.h"
#include "wipe/pal.h"
#include "wipe/spu.h"
#include <libspu.h>
#include "libspu_private.h"
#include "pal.h"
#define BASE 0x1f801c00u
#define RETURN_PC 0x80001000u
#define PARAM 0x801d0000u
#define TABLE 0x801d0100u
#define KINDS 9u
static FILE *output;
static bool tracing, audible;
static uint64_t origin;
static void emit(uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((uint8_t)(value >> (8 * i)), output) != EOF);
}
static void bus(bool write, uint64_t ticks, uint32_t address, uint16_t value)
{
    if (!tracing) return;
    emit(write); emit((uint32_t)(ticks - origin)); emit(address); emit(value);
}
static SpuReverbAttr *params;
static SPU_MALLOC *blocks;
uint16_t __real_spu_read_reg(uint32_t address);
void __real_spu_write_reg(uint32_t address, uint16_t value);
uint16_t __wrap_spu_read_reg(uint32_t address)
{
    uint16_t value = __real_spu_read_reg(address);
    bus(false, ship_psyz_clock()->ticks, address, value); return value;
}
void __wrap_spu_write_reg(uint32_t address, uint16_t value)
{
    bus(true, ship_psyz_clock()->ticks, address, value);
    __real_spu_write_reg(address, value);
}
static void advance(uint64_t ticks) { ship_psyz_advance_to(ticks); }
static uint64_t clock_ticks(void) { return ship_psyz_clock()->ticks; }
static void voice(unsigned config)
{
    static const uint8_t block[16] = {
        0,3,0x11,0x11,0x11,0x11,0x11,0x11,
        0x11,0x11,0x11,0x11,0x11,0x11,0x11,0x11
    };
    spu_reset();
    spu_write_ram(0x1000, block, sizeof block);
    spu_write_reg(BASE, 0x3fff); spu_write_reg(BASE + 2, 0x3fff);
    spu_write_reg(BASE + 4, 0x1000); spu_write_reg(BASE + 6, 0x200);
    spu_write_reg(BASE + 14, 0x200);
    spu_write_reg(BASE + 0x180, 0x3fff); spu_write_reg(BASE + 0x182, 0x3fff);
    spu_write_reg(BASE + 0x198, 0x1123); spu_write_reg(BASE + 0x19a, 0xa5a6);
    spu_write_reg(BASE + 0x188, 1);
    spu_write_reg(BASE + 0x1aa, (config & 1) ? 0xc080 : 0xc000);
}
static void setup(unsigned config)
{
    _spu_env = config & 1;
    _spu_mem_mode_plus = 3; _spu_mem_mode_unitM = 7;
    _spu_trans_mode = 0; _spu_transMode = 0; _spu_inTransfer = 1;
    _spu_tsa = 0x1357; _spu_keystat = (int32_t)0x80000093u;
    _spu_rev_flag = config & 1; _spu_rev_reserve_wa = config & 1;
    _spu_rev_offsetaddr = 0xf880;
    _spu_rev_attr = (SpuReverbAttr){.mode=7,.depth={0x1234,0x2468},.delay=17,.feedback=23};
    _spu_RQmask = 0; _spu_RQvoice = 0;
    _spu_AllocBlockNum = 2; _spu_AllocLastNum = 1;
    blocks[0] = (SPU_MALLOC){0x70000,0x10000};
    blocks[1] = (SPU_MALLOC){0x40080000,0};
    _spu_memList = (config & 2) ? blocks : NULL;
    for (unsigned i = 0; i < 24; ++i) _spu_voice_centerNote[i] = 0x1234 + i;
    for (unsigned i = 0; i < 10; ++i) _spu_RQ[i] = 0x5678 + i;
}
static void invoke(unsigned kind, unsigned config)
{
    unsigned selected = config % 3;
    *params = (SpuReverbAttr){.mask=kind == 5 ? 24 : selected == 0 ? 0 : 1,
        .mode=7 + (config & 1),.depth={0x4321,0x1234},.delay=23,.feedback=49};
    SpuReverbAttr saved = *params;
    switch (kind) {
    case 0: assert(_spu_init(0) == 0); break;
    case 1: assert(_spu_init(1) == 0); break;
    case 2: SpuInit(); break;
    case 3: SpuInitHot(); break;
    case 4: case 5: SpuSetReverbModeParam(params); break;
    case 6: SpuSetReverbVoice(selected == 2 ? 8 : selected, 0x803c00c3u); break;
    case 7: SpuSetReverb(selected); break;
    case 8: SpuClearReverbWorkArea(0); break;
    default: abort();
    }
    assert(params->mask == saved.mask && params->mode == saved.mode &&
        params->depth.left == saved.depth.left && params->depth.right == saved.depth.right &&
        params->delay == saved.delay && params->feedback == saved.feedback);
}
static void capture(void)
{
    int16_t pcm[2048]; size_t frames;
    while ((frames = spu_take(pcm, 1024)) != 0) {
        emit((uint32_t)frames);
        for (size_t i = 0; i < frames * 2; ++i) { audible |= pcm[i] != 0; emit((uint16_t)pcm[i]); }
    }
    emit(0);
    for (unsigned i = 0; i < 256; ++i) emit(spu_read_reg(BASE + i * 2));
    uint8_t ram[128];
    spu_read_ram(0x1000, ram, sizeof ram);
    assert(fwrite(ram, sizeof ram, 1, output) == 1);
    spu_read_ram(0x7ff80, ram, sizeof ram);
    assert(fwrite(ram, sizeof ram, 1, output) == 1);
    emit(_spu_trans_mode); emit(_spu_transMode); emit(_spu_inTransfer); emit(_spu_tsa);
    emit(_spu_keystat); emit(_spu_rev_flag); emit(_spu_rev_reserve_wa); emit(_spu_rev_offsetaddr);
    emit(_spu_rev_attr.mode); emit((uint16_t)_spu_rev_attr.depth.left | ((uint32_t)(uint16_t)_spu_rev_attr.depth.right << 16));
    emit(_spu_rev_attr.delay); emit(_spu_rev_attr.feedback);
    emit(_spu_RQmask); emit(_spu_RQvoice); emit(_spu_env); emit(_spu_isCalled);
    for (unsigned i = 0; i < 24; ++i) emit(_spu_voice_centerNote[i]);
    for (unsigned i = 0; i < 10; ++i) emit(_spu_RQ[i]);
}
int main(int argc, char **argv)
{
    assert(argc == 2); output = fopen(argv[1], "wb"); assert(output);
    params = malloc(sizeof *params); blocks = malloc(2 * sizeof *blocks); assert(params && blocks);
    if (sizeof(void *) > 4) assert((uintptr_t)params > UINT32_MAX && (uintptr_t)blocks > UINT32_MAX);
    ship_psyz_clock_reset(); gpu_gp1(0x08000009);
    ship_psyz_audio_start(spu_run); _spu_isCalled = 0;
    static const uint32_t placements[] = {0,1,2,3,4,5,21,22,23,57,58,59,
        1088,1089,1090,1124,1125,1126,5362,5363,5364,5398,5399,5400,
        9262,9263,9264,9298,9299,9300,13174,13175,13458,13459};
    unsigned count = 768 + sizeof placements / sizeof *placements;
    const uint64_t pal_base = (uint64_t)(768u * KINDS + 1u) * 196608u *
        PSX_FRAME_PAL_DEN / PSX_FRAME_PAL_NUM + 2u;
    for (unsigned phase = 0; phase < count; ++phase) {
        for (unsigned kind = 0; kind < KINDS; ++kind) {
            setup(phase);
            /* Predetermined monotonic inputs, never a target read from I. */
            uint64_t start = phase < 768 ?
                (uint64_t)(phase * KINDS + kind + 1u) * 196608u + phase :
                (pal_base + (phase - 768u) * KINDS + kind) *
                    PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN - placements[phase - 768];
            advance(start - 12288); voice(phase); advance(start);
            int16_t pcm[2048]; while (spu_take(pcm, 1024)) {}
            emit(phase); emit(kind); origin = clock_ticks(); tracing = true;
            invoke(kind, phase);
            tracing = false; emit(2); emit((uint32_t)(clock_ticks() - origin));
            advance(clock_ticks() + 12288); capture();
        }
    }
    assert(audible && fclose(output) == 0);
    free(params); free(blocks);
    printf("spu scheduling: %u captures, nine SDK paths at 768 sample phases and 34 PAL placements\n", count * KINDS);
    return 0;
}
