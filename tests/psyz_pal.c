/* Compare G's PAL clock against recorded retail timings without spending
 * millions of emulated instructions waiting for each boundary. The second
 * half exercises real SDK event/IRQ transitions on that logical clock. */
#include "pal.h"
#include "tick_scale.h"
#include "wipe/pal.h"
#include "wipe/gpu.h"
#include <kernel.h>
#include <libapi.h>
#include <libetc.h>
#include <libgpu.h>
extern int SetIntrMask(int);
extern void Psyz_KernelDmaComplete(int);
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static uint64_t callbacks;
static void OnField(void)
{
    assert(CheckCallback());
    ++callbacks;
    uint64_t before = ship_psyz_clock()->ticks;
    assert(VSync(0) == VSync(-1) + 1);
    assert(ship_psyz_clock()->ticks == before);
}

static unsigned timer_calls, dma_calls;
static long OnTimer(void)
{
    assert(CheckCallback());
    ++timer_calls;
    return 0;
}
static void OnDma(void)
{
    assert(CheckCallback());
    ++dma_calls;
}

static unsigned waited_for_gpu;
static void WaitForGpu(void)
{
    assert(CheckCallback());
    VSyncCallback(NULL);
    RECT rect = {5, 450, 9, 2};
    assert(ClearImage(&rect, 0x80, 0x40, 0x20) >= 0);
    assert(DrawSync(0) == 0);
    ++waited_for_gpu;
}

static void CheckKernel(void)
{
    ship_psyz_clock_reset();
    assert(VSyncCallback(OnField) == 0);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)OnField > UINT32_MAX);
#endif
    assert(VSyncCallback(NULL) == (intptr_t)OnField);
    long event = OpenEvent(RCntCNT2, EvSpINT, EvMdINTR, OnTimer);
    long flag = OpenEvent(RCntCNT2, EvSpINT, EvMdNOINTR, NULL);
    assert(event != -1 && flag != -1 && EnableEvent(event) && EnableEvent(flag));
    assert(SetRCnt(RCntCNT2, 3, RCntMdSC | RCntMdINTR));
    assert(StartRCnt(RCntCNT2));
    ship_psyz_advance_to(30);
    assert(timer_calls == 6 && ship_psyz_counter_read(2) == 0); /* Matches at 4 + 5*n. */
    assert(TestEvent(flag) == 1 && TestEvent(flag) == 0);
    EnterCriticalSection();
    ship_psyz_advance_to(60);
    assert(timer_calls == 6);
    ExitCriticalSection();
    assert(timer_calls == 7); /* One hardware latch, not six owed handlers. */
    assert(StopRCnt(RCntCNT2));
    ship_psyz_advance_to(90);
    assert(timer_calls == 7);
    assert(StartRCnt(RCntCNT2));
    assert(timer_calls == 8);
    ship_psyz_advance_to(92);
    assert(ship_psyz_counter_read(2) == 1);
    assert(ResetRCnt(RCntCNT2) && ship_psyz_counter_read(2) == 0);
    assert(StopRCnt(RCntCNT2));
    assert(CloseEvent(event) && CloseEvent(flag));

    assert(DMACallback(2, OnDma) == NULL);
    EnterCriticalSection();
    Psyz_KernelDmaComplete(2);
    Psyz_KernelDmaComplete(2);
    assert(dma_calls == 0);
    ExitCriticalSection();
    assert(dma_calls == 1);
    int mask = SetIntrMask(0);
    Psyz_KernelDmaComplete(2);
    assert(dma_calls == 1);
    SetIntrMask(mask);
    assert(dma_calls == 2);
    assert(DMACallback(2, NULL) == (void*)OnDma);

    long blank = OpenEvent(RCntCNT3, EvSpINT, EvMdNOINTR, NULL);
    assert(blank != -1 && EnableEvent(blank));
    assert(DMACallback(2, OnDma) == NULL);
    EnterCriticalSection();
    assert(WaitEvent(blank) == 1); /* Temporarily restores interrupts. */
    Psyz_KernelDmaComplete(2);
    assert(dma_calls == 2);
    ExitCriticalSection();
    assert(dma_calls == 3);
    assert(ship_psyz_clock()->fields == 2);
    assert(CloseEvent(blank));
    assert(StopCallback() && !StopCallback());
    uint64_t next = ship_psyz_clock()->next_field;
    assert(VSyncCallback(OnField) == 0);
    uint64_t seen = callbacks;
    ship_psyz_advance_to(next);
    assert(callbacks == seen);
    assert(RestartCallback() && callbacks == seen + 1);
    assert(!RestartCallback());
    assert(VSyncCallback(NULL) == (intptr_t)OnField);
    uint64_t before_wait = ship_psyz_clock()->fields;
    int waited = VSync(2);
    assert(waited == (int)ship_psyz_clock()->fields);
    assert(ship_psyz_clock()->fields == before_wait + 2);

    ship_psyz_clock_reset();
    timer_calls = 0;
    event = OpenEvent(RCntCNT0, EvSpINT, EvMdINTR, OnTimer);
    assert(event != -1 && EnableEvent(event));
    assert(SetRCnt(RCntCNT0, 1, RCntMdSC | RCntMdINTR) && StartRCnt(RCntCNT0));
    ship_psyz_advance_to(10000);
    assert(timer_calls == 3333); /* Target=1 waveform 0,0,1; no host-time clamp. */
    assert(StopRCnt(RCntCNT0) && CloseEvent(event));

    ship_psyz_clock_reset();
    dma_calls=0;
    assert(DMACallback(2,OnDma)==NULL);
    assert(ResetCallback()==0); /* Active initialization preserves handlers. */
    SwEnterCriticalSection();
    SwEnterCriticalSection(); /* SDK gate is deliberately not a nesting count. */
    Psyz_KernelDmaComplete(2);
    assert(!ship_psyz_interrupts_enabled() && dma_calls==0);
    SwExitCriticalSection();
    assert(ship_psyz_interrupts_enabled() && dma_calls==1);
    assert(StopCallback()==1);
    assert(ResetCallback()==1 && ResetCallback()==0);
    assert(DMACallback(2,NULL)==NULL); /* Reinitialization discarded the old owner. */
    Psyz_KernelDmaComplete(2);
    assert(dma_calls==1);
    assert(VSyncCallback(OnField)==0);
    assert(ResetCallback()==0);
    assert(VSyncCallback(NULL)==(intptr_t)OnField);

    ship_psyz_clock_reset();
    ResetGraph(0);
    VSyncCallback(WaitForGpu);
    ship_psyz_advance_to(0);
    assert(waited_for_gpu == 1 && ship_psyz_clock()->fields == 2);
    assert(ship_psyz_clock()->ticks == PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN);
    RECT rect = {5, 450, 9, 2};
    uint32_t pixels[9];
    assert(StoreImage(&rect, (u_long*)pixels) >= 0 && DrawSync(0) == 0);
    assert(pixels[0] == 0x11101110); /* Real transfer completed during IRQ wait. */
}

static void Sample(FILE *out, uint64_t ticks)
{
    uint64_t values[6];
    ship_psyz_advance_to(ticks);
    const ShipPsyzClock *clock = ship_psyz_clock();
    values[0] = clock->ticks;
    values[1] = clock->fields;
    values[2] = clock->next_field;
    values[3] = clock->frame_base;
    values[4] = (unsigned)VSync(1);
    values[5] = (unsigned)GetODE();
    assert(callbacks == values[1]);
    assert(fwrite(values, sizeof values, 1, out) == 1);
}

static void CheckTickScaling(void)
{
    /* Independently precomputed full-width products: sub-tick rounding,
     * long uptimes and modulo narrowing must agree on 32/64-bit compilers. */
    static const struct {
        uint64_t value, numerator;
        uint32_t denominator;
        uint64_t floor, ceil;
    } cases[] = {
        {UINT64_C(0), UINT64_C(482961862656), 709379u, UINT64_C(0), UINT64_C(0)},
        {UINT64_C(1), UINT64_C(482961862656), 709379u, UINT64_C(680823), UINT64_C(680824)},
        {UINT64_C(709378), UINT64_C(482961862656), 709379u, UINT64_C(482961181832), UINT64_C(482961181833)},
        {UINT64_C(709379), UINT64_C(482961862656), 709379u, UINT64_C(482961862656), UINT64_C(482961862656)},
        {UINT64_C(709380), UINT64_C(482961862656), 709379u, UINT64_C(482962543479), UINT64_C(482962543480)},
        {UINT64_C(4294967295), UINT64_C(482961862656), 709379u, UINT64_C(2924114478776227), UINT64_C(2924114478776228)},
        {UINT64_C(281474976723001), UINT64_C(482961862656), 709379u, UINT64_C(7167325797006573016), UINT64_C(7167325797006573017)},
        {UINT64_C(18446744073709551615), UINT64_C(482961862656), 709379u, UINT64_C(8418532941739427821), UINT64_C(8418532941739427822)},
        {UINT64_C(0), UINT64_C(709379), 3612672u, UINT64_C(0), UINT64_C(0)},
        {UINT64_C(1), UINT64_C(709379), 3612672u, UINT64_C(0), UINT64_C(1)},
        {UINT64_C(3612671), UINT64_C(709379), 3612672u, UINT64_C(709378), UINT64_C(709379)},
        {UINT64_C(3612672), UINT64_C(709379), 3612672u, UINT64_C(709379), UINT64_C(709379)},
        {UINT64_C(3612673), UINT64_C(709379), 3612672u, UINT64_C(709379), UINT64_C(709380)},
        {UINT64_C(4294967295), UINT64_C(709379), 3612672u, UINT64_C(843353508), UINT64_C(843353509)},
        {UINT64_C(281474976723001), UINT64_C(709379), 3612672u, UINT64_C(55270015521139), UINT64_C(55270015521140)},
        {UINT64_C(18446744073709551615), UINT64_C(709379), 3612672u, UINT64_C(3622175737034529571), UINT64_C(3622175737034529572)},
        {UINT64_C(0), UINT64_C(709379), 1538095104u, UINT64_C(0), UINT64_C(0)},
        {UINT64_C(1), UINT64_C(709379), 1538095104u, UINT64_C(0), UINT64_C(1)},
        {UINT64_C(1538095103), UINT64_C(709379), 1538095104u, UINT64_C(709378), UINT64_C(709379)},
        {UINT64_C(1538095104), UINT64_C(709379), 1538095104u, UINT64_C(709379), UINT64_C(709379)},
        {UINT64_C(1538095105), UINT64_C(709379), 1538095104u, UINT64_C(709379), UINT64_C(709380)},
        {UINT64_C(4294967295), UINT64_C(709379), 1538095104u, UINT64_C(1980865), UINT64_C(1980866)},
        {UINT64_C(281474976723001), UINT64_C(709379), 1538095104u, UINT64_C(129818004747), UINT64_C(129818004748)},
        {UINT64_C(18446744073709551615), UINT64_C(709379), 1538095104u, UINT64_C(8507752758742289), UINT64_C(8507752758742290)},
        {UINT64_C(0), UINT64_C(1538095104), 709379u, UINT64_C(0), UINT64_C(0)},
        {UINT64_C(1), UINT64_C(1538095104), 709379u, UINT64_C(2168), UINT64_C(2169)},
        {UINT64_C(709378), UINT64_C(1538095104), 709379u, UINT64_C(1538092935), UINT64_C(1538092936)},
        {UINT64_C(709379), UINT64_C(1538095104), 709379u, UINT64_C(1538095104), UINT64_C(1538095104)},
        {UINT64_C(709380), UINT64_C(1538095104), 709379u, UINT64_C(1538097272), UINT64_C(1538097273)},
        {UINT64_C(4294967295), UINT64_C(1538095104), 709379u, UINT64_C(9312466492917), UINT64_C(9312466492918)},
        {UINT64_C(281474976723001), UINT64_C(1538095104), 709379u, UINT64_C(610301804248732768), UINT64_C(610301804248732769)},
        {UINT64_C(18446744073709551615), UINT64_C(1538095104), 709379u, UINT64_C(4197889688455788511), UINT64_C(4197889688455788512)},
        {UINT64_C(0), UINT64_C(8), 1u, UINT64_C(0), UINT64_C(0)},
        {UINT64_C(1), UINT64_C(8), 1u, UINT64_C(8), UINT64_C(8)},
        {UINT64_C(0), UINT64_C(8), 1u, UINT64_C(0), UINT64_C(0)},
        {UINT64_C(1), UINT64_C(8), 1u, UINT64_C(8), UINT64_C(8)},
        {UINT64_C(2), UINT64_C(8), 1u, UINT64_C(16), UINT64_C(16)},
        {UINT64_C(4294967295), UINT64_C(8), 1u, UINT64_C(34359738360), UINT64_C(34359738360)},
        {UINT64_C(281474976723001), UINT64_C(8), 1u, UINT64_C(2251799813784008), UINT64_C(2251799813784008)},
        {UINT64_C(18446744073709551615), UINT64_C(8), 1u, UINT64_C(18446744073709551608), UINT64_C(18446744073709551608)},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        assert(ship_tick_scale(cases[i].value, cases[i].numerator, cases[i].denominator, false) == cases[i].floor);
        assert(ship_tick_scale(cases[i].value, cases[i].numerator, cases[i].denominator, true) == cases[i].ceil);
    }
}

int main(int argc, char **argv)
{
    CheckTickScaling();
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb");
    assert(out);
    ship_psyz_clock_reset();
    ResetGraph(0);
    assert(VSyncCallback(OnField) == 0);
    gpu_gp1(0x08000009);
    Sample(out, 0);
    for (uint64_t field = 1; field <= 2048; ++field) {
        uint64_t boundary = field * PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN;
        Sample(out, boundary - 1);
        Sample(out, boundary);
        Sample(out, boundary + 1);
    }
    Sample(out, 20000 * PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN);
    assert(callbacks == 20001);
    assert(fclose(out) == 0);
    CheckKernel();
    ship_psyz_clock_reset();
    ship_psyz_advance_to(0);
    const uint64_t origin = 1651 * PSX_FRAME_PAL_NUM;
    ship_psyz_field_phase_set((uint32_t)(origin % PSX_FRAME_PAL_DEN));
    for (uint64_t i = 1; i <= 64; ++i) {
        const uint64_t next = (origin + i * PSX_FRAME_PAL_NUM) / PSX_FRAME_PAL_DEN -
                              origin / PSX_FRAME_PAL_DEN;
        assert(ship_psyz_clock()->next_field == next);
        ship_psyz_advance_to(next);
    }
    printf("PAL: pointers=%zu; 6146 boundary/burst snapshots, 20001 fields; exact phase, field bit and callback count\n", sizeof(void*));
    return 0;
}
