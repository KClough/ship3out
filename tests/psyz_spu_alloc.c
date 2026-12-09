/* Original SDK instructions versus M's native allocator/address frontend and
 * CdMix: results, list/register state, elapsed ticks, and for short calls a
 * PAL field placed at every tick (field tick and CD attenuation visibility).
 * The recorded reference ran the original SDK bodies without guest bindings.
 * DSP is shared: audible output is frontend integration, not hardware proof. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "wipe/spu.h"
#include <libcd.h>
#include <libetc.h>
#include <libspu.h>
#include "cd_audio.h"
#include "libspu_private.h"
#include "pal.h"
#define BASE 0x1f801c00u
#define TABLE 0x801d0000u
#define VOLUME (TABLE + RECORDS * 8u)
#define RETURN_PC 0x80001000u
#define RECORDS 130
#define SENTINEL 0xa55a369cu
#define SWEEP_LIMIT 400u

enum { INIT, ALLOC, FREE, RESERVE, ADDRESS, CDMIX };
static FILE *output;
static unsigned calls, sequences, placements;
static bool watching, field_applied;
static uint64_t origin;
static uint32_t field_tick, volume = 0x00800080u;
static SPU_MALLOC *blocks;
typedef struct {
    SPU_MALLOC list[RECORDS], *mem_list;
    int block_num, last_num;
    int32_t reserve_wa, offsetaddr;
    u16 tsa;
} State;
static int16_t probe_before[2];
static uint64_t ticks(void) { return ship_psyz_clock()->ticks; }
static void probe(int16_t pcm[2])
{
    pcm[0] = 1000; pcm[1] = -3000;
    ship_psyz_cd_mix(pcm, 1);
}
static bool attenuation_applied(void)
{
    int16_t pcm[2];
    probe(pcm);
    return pcm[0] != probe_before[0] || pcm[1] != probe_before[1];
}
static void on_field(void)
{
    if (!watching) return;
    assert(field_tick == UINT32_MAX);
    field_tick = (uint32_t)(ticks() - origin);
    field_applied = attenuation_applied();
}
static void emit(uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((value >> (i * 8)) & 255u, output) != EOF);
}
static uint32_t field(unsigned index, unsigned word)
{
    return word ? blocks[index].size : blocks[index].addr;
}
static void save(State *s)
{
    *s = (State){.mem_list = _spu_memList, .block_num = _spu_AllocBlockNum,
        .last_num = _spu_AllocLastNum, .reserve_wa = _spu_rev_reserve_wa,
        .offsetaddr = _spu_rev_offsetaddr, .tsa = _spu_tsa};
    for (unsigned i = 0; i < RECORDS; ++i) s->list[i] = blocks[i];
}
static void restore(const State *s)
{
    for (unsigned i = 0; i < RECORDS; ++i) blocks[i] = s->list[i];
    _spu_memList = s->mem_list; _spu_AllocBlockNum = s->block_num;
    _spu_AllocLastNum = s->last_num; _spu_rev_reserve_wa = s->reserve_wa;
    _spu_rev_offsetaddr = s->offsetaddr; _spu_tsa = s->tsa;
}
static uint32_t call(unsigned op, uint32_t arg)
{
    uint32_t result = 0;
    CdlATV v = {(u_char)arg, (u_char)(arg >> 8), (u_char)(arg >> 16), (u_char)(arg >> 24)};
    switch (op) {
    case INIT: result = (uint32_t)SpuInitMalloc((int32_t)arg, (char *)blocks); break;
    case ALLOC: result = (uint32_t)SpuMalloc((int32_t)arg); break;
    case FREE: SpuFree(arg); break;
    case RESERVE: result = (uint32_t)SpuReserveReverbWorkArea((int32_t)arg); break;
    case ADDRESS: result = (uint32_t)SpuSetTransferStartAddr(arg); break;
    case CDMIX: result = (uint32_t)CdMix(&v); break;
    default: abort();
    }
    return result;
}
/* Put the next PAL field `cut` ticks after the call starts. */
static void place(uint32_t cut)
{
    const ShipPsyzClock *clock = ship_psyz_clock();
    if (clock->next_field - clock->ticks < cut) ship_psyz_advance_to(clock->next_field);
    ship_psyz_advance_to(clock->next_field - cut);
}
static void arm(void)
{
    probe(probe_before);
    field_tick = UINT32_MAX;
    field_applied = false;
    origin = ticks();
    watching = true;
}
static uint32_t invoke(unsigned op, uint32_t arg)
{
    ++calls;
    State before, after;
    save(&before);
    const uint32_t volume_before = volume;
    ship_psyz_advance_to(ship_psyz_clock()->next_field); /* a whole field clear */
    arm();
    const uint32_t result = call(op, arg);
    watching = false;
    const uint32_t elapsed = (uint32_t)(ticks() - origin);
    assert(field_tick == UINT32_MAX);
    emit(op); emit(arg); emit(result); emit(elapsed); emit(attenuation_applied());
    emit((uint32_t)_spu_AllocBlockNum); emit((uint32_t)_spu_AllocLastNum);
    emit(_spu_memList == blocks); emit((uint32_t)_spu_rev_reserve_wa); emit(_spu_tsa);
    for (unsigned i = 0; i < RECORDS; ++i) {
        emit(field(i, 0)); emit(field(i, 1));
    }
    for (unsigned i = 0; i < 256; ++i) emit(spu_read_reg(BASE + i * 2));
    if (op == CDMIX) volume = arg;
    if (elapsed > SWEEP_LIMIT) return result;
    save(&after);
    for (uint32_t cut = 1; cut <= elapsed; ++cut) {
        restore(&before);
        if (op == CDMIX) call(CDMIX, volume_before);
        place(cut);
        arm();
        call(op, arg);
        watching = false;
        emit(field_tick); emit(field_applied); emit((uint32_t)(ticks() - origin));
        ++placements;
    }
    restore(&after);
    if (op == CDMIX) call(CDMIX, arg);
    /* The reference's placed fields mint audio; these calls never write SPU registers. */
    spu_reset();
    return result;
}
static void begin(unsigned capacity, uint32_t reverb)
{
    ++sequences;
    spu_reset();
    _spu_mem_mode_plus = 3; _spu_mem_mode_unitM = 7;
    _spu_rev_reserve_wa = 0; _spu_rev_offsetaddr = (int32_t)reverb;
    _spu_AllocBlockNum = 0; _spu_AllocLastNum = 0; _spu_memList = NULL;
    _spu_tsa = 0x1357;
    for (unsigned i = 0; i < RECORDS; ++i) blocks[i] = (SPU_MALLOC){SENTINEL, SENTINEL};
    assert(invoke(INIT, 0) == 0);
    assert(invoke(INIT, 0xffffffffu) == 0);
    assert(invoke(INIT, capacity) == capacity);
    assert(field(0, 0) == 0x40001010u && field(0, 1) == 0x7eff0u);
}
/* Each matrix differs from its predecessor in a probe-visible way. */
static void mix_cases(void)
{
    const uint32_t volumes[] = {0x00400040u, 0x10203040u, 0x80008000u, 0x7f01ff00u, 0x00800080u};
    for (unsigned i = 0; i < sizeof volumes / sizeof *volumes; ++i)
        assert(invoke(CDMIX, volumes[i]) == 1);
}
static void boundary_cases(void)
{
    const uint32_t sizes[] = {0,1,2,7,8,9,15,16,17,0x7efe7,0x7efe8,0x7eff0,
        0x7eff1,0x80000,0x7ffffff8,0x7fffffffu,0x80000000u,0xfffffff8u,0xffffffffu};
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
        begin(8, 0xf000);
        uint32_t a = invoke(ALLOC, sizes[i]);
        if (a != UINT32_MAX && sizes[i] >= 8 && sizes[i] < 0x7eff0)
            invoke(FREE, a);
    }
    const uint32_t addresses[] = {0,0x100f,0x1010,0x1011,0x1017,0x1018,
        0x7fff0,0x7fff7,0x7fff8,0x7fff9,0x80000,UINT32_MAX};
    begin(8, 0xf000);
    for (unsigned i = 0; i < sizeof addresses / sizeof *addresses; ++i)
        invoke(ADDRESS, addresses[i]);
}
static void lifecycle_cases(void)
{
    for (unsigned capacity = 1; capacity <= 12; ++capacity) {
        for (unsigned pattern = 0; pattern < 4; ++pattern) {
            begin(capacity, 0xf000);
            uint32_t addresses[12];
            for (unsigned i = 0; i < capacity; ++i) {
                addresses[i] = invoke(ALLOC, 0x80u + (i % 3) * 0x29u);
                assert(addresses[i] != UINT32_MAX);
            }
            assert(invoke(ALLOC, 0x100) == UINT32_MAX);
            for (unsigned i = pattern & 1; i < capacity; i += 2)
                invoke(FREE, addresses[i]);
            invoke(FREE, 0x1021); /* interior/unknown address cannot release */
            if (pattern & 2) {
                for (unsigned i = 0; i < capacity / 2; ++i)
                    invoke(ALLOC, 0x40 + i * 8);
            }
            for (unsigned i = capacity; i > 0; --i)
                invoke(FREE, addresses[i - 1]);
            invoke(ALLOC, 0x500);
        }
    }
    /* Game's full 128-slot caller table includes one extra terminal record. */
    begin(128, 0xf000);
    uint32_t addresses[128];
    for (unsigned i = 0; i < 128; ++i) addresses[i] = invoke(ALLOC, 0x100);
    assert(invoke(ALLOC, 0x100) == UINT32_MAX);
    for (unsigned i = 0; i < 128; ++i) invoke(FREE, addresses[127 - i]);
    assert(field(0, 0) == 0x40001010u && field(0, 1) == 0x7eff0u);
    assert(field(129, 0) == SENTINEL && field(129, 1) == SENTINEL);
}
static void reuse_cases(void)
{
    begin(8, 0xf000);
    uint32_t a = invoke(ALLOC, 0x100);
    uint32_t b = invoke(ALLOC, 0x200);
    uint32_t c = invoke(ALLOC, 0x100);
    invoke(FREE, b);
    assert(invoke(ALLOC, 0x200) == b); /* exact hole, no split */
    invoke(FREE, b);
    invoke(FREE, a);
    assert(invoke(ALLOC, 0x280) == a); /* merge adjacent holes then split */
    invoke(FREE, c);
    invoke(FREE, a);
    assert(field(0, 0) == 0x40001010u && field(0, 1) == 0x7eff0u);
    invoke(ALLOC, 0x800);
    assert(invoke(INIT, 0) == 0); /* invalid init preserves live ownership */
    assert(invoke(INIT, 0x80000000u) == 0);
    assert(invoke(INIT, 4) == 4); /* valid reinit discards old ledger */
    assert(invoke(ALLOC, 0x100) == 0x1010);

    begin(8, 0xf000);
    assert(invoke(RESERVE, 1) == 1);
    assert(invoke(ALLOC, 0x76ff0) == 0x1010); /* exactly below work area */
    assert(invoke(ALLOC, 8) == UINT32_MAX);
    assert(invoke(RESERVE, 0) == 0);
    assert(invoke(ALLOC, 8) == 0x78000);
    assert(invoke(RESERVE, 1) == 0); /* allocation now overlaps work area */
    invoke(FREE, 0x78000);
    assert(invoke(RESERVE, 1) == 1);
}
static void reservation_cases(void)
{
    const uint32_t starts[] = {0x202,0x203,0x4000,0xf000,0xffff,0x10000};
    for (unsigned i = 0; i < sizeof starts / sizeof *starts; ++i) {
        for (unsigned allocated = 0; allocated < 2; ++allocated) {
            begin(8, starts[i]);
            if (allocated) invoke(ALLOC, 0x1000);
            invoke(RESERVE, 1);
            invoke(ALLOC, 0x70000);
            invoke(RESERVE, 0);
            invoke(RESERVE, UINT32_MAX);
            invoke(ALLOC, 0x100);
        }
    }
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    output = fopen(argv[1], "wb"); assert(output);
    blocks = malloc(RECORDS * sizeof *blocks); assert(blocks);
    if (sizeof(void *) > 4) assert((uintptr_t)blocks > UINT32_MAX);
    ship_psyz_clock_reset();
    assert(VSyncCallback(on_field) == 0);
    boundary_cases(); lifecycle_cases(); reuse_cases(); reservation_cases(); mix_cases();
    free(blocks); _spu_memList = NULL;
    assert(fclose(output) == 0);
    printf("spu allocation: %u lifecycle sequences, %u original/native SDK calls, %u field placements\n",
        sequences, calls, placements);
    return 0;
}
