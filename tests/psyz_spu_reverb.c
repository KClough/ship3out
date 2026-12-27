/* Native reverb against recorded retail captures. The reference fixture
 * invoked the retail DMA handler before each WaitEvent stub, not through
 * automatic IRQ dispatch. G uses its real DMA4/kernel/event chain. This is
 * not independent automatic-IRQ timing or hardware evidence. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wipe/spu.h"
#include <kernel.h>
#include <libapi.h>
#include <libspu.h>
#include "libspu_private.h"
#include "pal.h"
#include "sound_state.h"
#define BASE 0x1f801c00u
#define RETURN_PC 0x80001000u
#define CALLBACK_PC 0x80001004u
#define PARAM 0x80020000u
#define TABLE 0x801d0000u
#define RAM_SIZE 0x80000u
#define RECORDS 9

static FILE *output;
static uint8_t *ram, *baseline;
static unsigned sequences, calls, callbacks, waits;
static bool callback_allowed;
static SPU_MALLOC *blocks;
static ShipSoundState *game;
static SpuReverbAttr *params;
static void on_callback(void)
{
    assert(callback_allowed);
    ++callbacks;
}
static void emit(uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((value >> (i * 8)) & 255u, output) != EOF);
}
static void game_state(uint8_t enabled, uint8_t reserved, uint8_t active, uint8_t depth)
{
    game->reverb = (ShipSoundReverb){enabled, reserved, active, depth};
}
static void snapshot(bool changed_ram)
{
    emit(callbacks); emit(spu_transfer_addr());
    emit((uint32_t)_spu_rev_flag); emit((uint32_t)_spu_rev_reserve_wa);
    emit((uint32_t)_spu_rev_offsetaddr); emit((uint32_t)_spu_rev_attr.mode);
    emit((uint16_t)_spu_rev_attr.depth.left | ((uint32_t)(uint16_t)_spu_rev_attr.depth.right << 16));
    emit((uint32_t)_spu_rev_attr.delay); emit((uint32_t)_spu_rev_attr.feedback);
    emit((uint32_t)_spu_trans_mode); emit((uint32_t)_spu_transMode);
    emit((uint32_t)_spu_inTransfer); emit(_spu_tsa);
    emit(_spu_transferCallback == on_callback);
    for (unsigned i = 0; i < RECORDS; ++i) { emit(blocks[i].addr); emit(blocks[i].size); }
    emit(game->reverb.enabled); emit(game->reverb.reserved); emit(game->reverb.active); emit(game->reverb.depth);
    for (unsigned i = 0; i < 256; ++i) emit(spu_read_reg(BASE + i * 2));
    spu_read_ram(0, ram, RAM_SIZE);
    if (changed_ram) {
        assert(fwrite(ram, RAM_SIZE, 1, output) == 1);
        memcpy(baseline, ram, RAM_SIZE);
    } else {
        assert(memcmp(ram, baseline, RAM_SIZE) == 0);
    }
}
static void begin(bool enabled, uint32_t transfer_mode, bool callback)
{
    ++sequences;
    spu_reset();
    for (unsigned i = 0; i < RAM_SIZE; ++i) baseline[i] = (uint8_t)(i * 29u + (i >> 8) + 0x5bu);
    spu_write_ram(0, baseline, RAM_SIZE);
    for (unsigned i = 0; i < 32; ++i) spu_write_reg(BASE + 0x1c0 + i * 2, (uint16_t)(0x8080u ^ (i * 0x321u)));
    spu_write_reg(BASE + 0x184, 0x1357); spu_write_reg(BASE + 0x186, 0x2468);
    spu_write_reg(BASE + 0x1aa, enabled ? 0xc08f : 0xc00f);
    callbacks = 0; waits = 0; callback_allowed = false;
    game_state(2, 0, 2, 0xc8);
    _spu_rev_flag = enabled; _spu_rev_reserve_wa = 0; _spu_rev_offsetaddr = 0xfffe;
    _spu_rev_attr = (SpuReverbAttr){.mode=0, .depth={.left=(short)0xfedc, .right=(short)0xabcd},
        .delay=0x1357, .feedback=0x2468};
    _spu_inTransfer = sequences & 1;
    SpuSetTransferCallback(callback ? on_callback : NULL);
    _spu_env = 0; _spu_mem_mode_plus = 3; _spu_mem_mode_unitM = 7; _spu_tsa = 0x1357;
    for (unsigned i = 0; i < RECORDS; ++i) blocks[i] = (SPU_MALLOC){0xa55a369c,0xa55a369c};
    TestEvent(_spu_EVdma);
    assert(SpuInitMalloc(RECORDS - 1, (char *)blocks) == RECORDS - 1);
    assert(SpuSetTransferMode((int32_t)transfer_mode) == (transfer_mode == 1));
}
static uint32_t mode(uint32_t mask, uint32_t selected, uint16_t left, uint16_t right,
                     uint32_t delay, uint32_t feedback, bool changed_ram)
{
    ++calls;
    emit(0); emit(mask); emit(selected); emit(left); emit(right); emit(delay); emit(feedback);
    *params = (SpuReverbAttr){.mask=mask, .mode=(int32_t)selected,
        .depth={.left=(short)left, .right=(short)right}, .delay=(int32_t)delay, .feedback=(int32_t)feedback};
    SpuReverbAttr saved = *params;
    uint64_t start = ship_psyz_clock()->ticks;
    uint32_t result = (uint32_t)SpuSetReverbModeParam(params);
    emit((uint32_t)(ship_psyz_clock()->ticks - start));
    assert(params->mask == saved.mask && params->mode == saved.mode &&
        params->depth.left == saved.depth.left && params->depth.right == saved.depth.right &&
        params->delay == saved.delay && params->feedback == saved.feedback);
    emit(result); snapshot(changed_ram);
    return result;
}
static uint32_t allocate(uint32_t size)
{
    uint32_t result = (uint32_t)SpuMalloc(size);
    emit(1); emit(size); emit(result); return result;
}
static uint32_t clear(uint32_t selected)
{
    ++calls; emit(2); emit(selected);
    uint64_t start = ship_psyz_clock()->ticks;
    uint32_t result = (uint32_t)SpuClearReverbWorkArea((int32_t)selected);
    emit((uint32_t)(ship_psyz_clock()->ticks - start));
    emit(result); snapshot(result == 0);
    assert(callbacks == 0);
    return result;
}
static void action(unsigned operation, uint8_t value, bool changed_ram)
{
    ++calls; emit(operation + 3); emit(value);
    switch (operation) {
    case 0: ship_sound_reverb_enable(&game->reverb); break;
    case 1: ship_sound_reverb_activate(&game->reverb); break;
    case 2: ship_sound_reverb_depth(game, value); break;
    default: abort();
    }
    snapshot(changed_ram);
    assert(callbacks == 0);
}
static void mode_cases(void)
{
    for (unsigned preset = 0; preset < 10; ++preset) {
        begin(preset & 1, 0, false);
        assert(mode(1, preset, 0x4321, 0xcdef, 23, 49, false) == 0);
        assert(mode(2, 0xffffffffu, 0x8000, 0xffff, 0, 0, false) == 0);
        assert(mode(4, 0xffffffffu, 0x7fff, 0x1234, 0, 0, false) == 0);
        assert(mode(0x18, 0xffffffffu, 0, 0, 63, 97, false) == 0);
    }
    const unsigned cached[] = {0,4,7,8};
    for (unsigned c = 0; c < 4; ++c) {
        for (unsigned mask = 0; mask < 32; ++mask) {
            begin(mask & 1, 0, false);
            assert(mode(1, cached[c], 0, 0, 0, 0, false) == 0);
            assert(mode(mask, 8, 0x9876, 0x4567, 21, 113, false) == 0);
        }
    }
    const uint32_t edges[] = {0,1,63,127,128,255,UINT32_MAX,0x80000000u,
        0x7fffffffu,0x40000000u,0x000fffffu,0x00100000u,0x0007ffffu};
    for (unsigned preset = 7; preset <= 8; ++preset) {
        begin(true, 0, false);
        assert(mode(1, preset, 0, 0, 0, 0, false) == 0);
        for (unsigned i = 0; i < sizeof edges / sizeof *edges; ++i) {
            assert(mode(8, 0, 0, 0, edges[i], 0, false) == 0);
            assert(mode(16, 0, 0, 0, 0, edges[i], false) == 0);
            assert(mode(24, 0, 0, 0, edges[i], edges[i], false) == 0);
        }
    }
    const uint32_t invalid[] = {10,0x10a,0x200,0x7fffffffu,0x80000000u,UINT32_MAX};
    begin(true, 0, false);
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; ++i)
        assert(mode(31, invalid[i], 1, 2, 3, 4, false) == UINT32_MAX);
    assert(mode(0x80000000u, UINT32_MAX, 1, 2, 3, 4, false) == 0);
    begin(true, 0, false);
    assert(allocate(0x7eff0) == 0x1010);
    assert(mode(31, 4, 1, 2, 3, 4, false) == UINT32_MAX);
}
static void clear_cases(void)
{
    for (unsigned preset = 0; preset < 10; ++preset) {
        for (unsigned selected = 0; selected < 2; ++selected) {
            begin(true, selected, true);
            assert(clear(preset) == 0);
            uint32_t units = preset ? (uint32_t)_spu_rev_startaddr[preset] : 0xfff0u;
            unsigned chunks = (((0x10000u - units) << 3) + 1023u) / 1024u;
            assert(TestEvent(_spu_EVdma) == 0);
            emit(chunks);
        }
        begin(false, 0, false);
        assert(mode(1, preset | 0x100u, 0, 0, 0, 0, true) == 0);
    }
    begin(true, UINT32_MAX, true);
    assert(clear(UINT32_MAX) == UINT32_MAX);
    assert(clear(10) == UINT32_MAX);
    assert(allocate(0x7eff0) == 0x1010);
    assert(clear(4) == UINT32_MAX);
    begin(true, 2, false);
    assert(allocate(0x7efb0) == 0x1010);
    /* Retail OFF validates fffe, but clears the wider fff0 tail. Preserve its
     * actual writes, including overlap below that validation point. */
    assert(clear(0) == 0);
}
static void game_cases(void)
{
    for (unsigned blocked = 0; blocked < 4; ++blocked) {
        begin(true, 1, true);
        if (blocked == 0) game_state(0, 0, 2, 200);
        if (blocked == 1) game_state(2, 2, 2, 200);
        if (blocked == 2) assert(allocate(0x7eff0) == 0x1010);
        action(0, 0, blocked == 3);
        action(0, 0, false); /* second enable preserves ownership/depth */
    }
    for (unsigned blocked = 0; blocked < 3; ++blocked) {
        begin(false, 0, false);
        game_state(blocked == 0 ? 0 : 2, blocked == 1 ? 0 : 2, 2, 200);
        if (blocked != 2) {
            action(1, 0, false);
        } else {
            const uint8_t depths[] = {0,1,63,64,127,128,129,254,255};
            for (unsigned i = 0; i < sizeof depths / sizeof *depths; ++i) {
                game_state(2, 2, 2, depths[i]);
                action(1, 0, false);
            }
        }
    }
    for (unsigned active = 0; active < 2; ++active) {
        begin(false, 0, false);
        game_state(2, 2, active ? 2 : 0, 200);
        const uint8_t depths[] = {0,1,63,64,126,127,128,129,254,255};
        for (unsigned i = 0; i < sizeof depths / sizeof *depths; ++i)
            action(2, depths[i], false);
    }
    begin(true, 0, false);
    game_state(0, 2, 2, 200); action(2, 255, false);
    game_state(2, 0, 2, 200); action(2, 255, false);
    begin(true, 1, true);
    action(0, 0, true); action(1, 0, false);
    action(2, 127, false); action(2, 0, false); action(0, 0, false);
    begin(true, 1, true);
    EnterCriticalSection();
    assert(SpuClearReverbWorkArea(4) == 0);
    assert(!ship_psyz_interrupts_enabled()); /* wait restored the caller's gate */
    ExitCriticalSection();
    assert(callbacks == 0 && _spu_transferCallback == on_callback && _spu_transMode == 1);
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    output = fopen(argv[1], "wb"); assert(output);
    ram = malloc(RAM_SIZE); baseline = malloc(RAM_SIZE); assert(ram && baseline);
    blocks = malloc(RECORDS * sizeof *blocks);
    params = malloc(sizeof *params); game = malloc(sizeof *game);
    assert(blocks && params && game);
    game->driver = &ship_sound_spu;
    if (sizeof(void *) > 4) {
        assert((uintptr_t)blocks > UINT32_MAX && (uintptr_t)params > UINT32_MAX && (uintptr_t)game > UINT32_MAX);
    }
    ship_psyz_clock_reset(); SpuStart();
    mode_cases(); clear_cases(); game_cases();
    assert(fclose(output) == 0);
    free(ram); free(baseline);
    free(blocks); free(params); free(game);
    printf("spu reverb: %u mode/clear/game calls; full registers, SDK/game state and cleared RAM captured\n", calls);
    return 0;
}
