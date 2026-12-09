/* SDK call timing is distinct from instantaneous device counter semantics.
 * Recorded reference timings come from retail 80162c80 instruction counts. */
#include "wipe/gpu.h"
#include "pal.h"
#include <kernel.h>
#include <libapi.h>
#include <libetc.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static unsigned interrupts;
static uint64_t interrupt_tick;

static long ResetSampledCounter(void)
{
    assert(CheckCallback());
    ++interrupts;
    interrupt_tick = ship_psyz_clock()->ticks;
    assert(ResetRCnt(RCntCNT2) && StopRCnt(RCntCNT0));
    return 0;
}

static void CheckCrossedInterrupts(void)
{
    const unsigned targets[] = {3, 9};
    const unsigned expected_samples[] = {3, 7};
    for (unsigned i = 0; i < 2; ++i) {
        ship_psyz_clock_reset();
        gpu_gp1(0);
        gpu_gp1(0x08000009);
        interrupts = 0;
        assert(SetRCnt(RCntCNT2, 65535, RCntMdSC | RCntMdNOINTR));
        assert(SetRCnt(RCntCNT0, targets[i], RCntMdSC | RCntMdINTR));
        long event = OpenEvent(RCntCNT0, EvSpINT, EvMdINTR, ResetSampledCounter);
        assert(event != -1 && EnableEvent(event) && StartRCnt(RCntCNT0));
        /* IRQ at tick 4 resets before the load; IRQ at tick 10 resets after
         * the load. The return value must retain the actual tick-8 sample. */
        assert(GetRCnt(RCntCNT2) == (long)expected_samples[i]);
        assert(interrupts == 1 && interrupt_tick == targets[i] + 1);
        assert(ship_psyz_clock()->ticks == 13);
        assert(CloseEvent(event));
    }
    ship_psyz_clock_reset();
    interrupts = 0;
    assert(SetRCnt(RCntCNT2, 65535, RCntMdSC | RCntMdNOINTR));
    assert(SetRCnt(RCntCNT0, 3, RCntMdSC | RCntMdINTR));
    long event = OpenEvent(RCntCNT0, EvSpINT, EvMdINTR, ResetSampledCounter);
    assert(event != -1 && EnableEvent(event) && StartRCnt(RCntCNT0));
    EnterCriticalSection();
    assert(GetRCnt(RCntCNT2) == 7 && interrupts == 0);
    assert(ship_psyz_clock()->ticks == 13);
    ExitCriticalSection();
    assert(interrupts == 1 && interrupt_tick == 13);
    assert(CloseEvent(event));
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb");
    assert(out);
    const uint64_t entries[] = {0, 1, 5, 4330, 4337, 4340};
    const uint16_t targets[] = {1, 3, 65535};
    unsigned cases = 0;
    for (unsigned index = 0; index < 3; ++index)
        for (unsigned system = 0; system < 2; ++system)
            for (unsigned target = 0; target < 3; ++target)
                for (unsigned phase = 0; phase < 6; ++phase) {
                    uint64_t entry = entries[phase], returned;
                    uint32_t value;
                    ship_psyz_clock_reset();
                    gpu_gp1(0);
                    gpu_gp1(0x08000009);
                    assert(SetRCnt(0xf2000000u + index, targets[target],
                        RCntMdNOINTR | (system ? RCntMdSC : 0)));
                    ship_psyz_advance_to(entry);
                    value = (uint32_t)GetRCnt(0xf2000000u + index);
                    returned = ship_psyz_clock()->ticks;
                    assert(returned == entry + 13);
                    if (index == 1 && !system && targets[target] == 65535 && entry == 4330)
                        assert(value == 1);
                    uint8_t record[16];
                    for (unsigned byte = 0; byte < 8; ++byte) {
                        record[byte] = (uint64_t)value >> (byte * 8);
                        record[byte + 8] = returned >> (byte * 8);
                    }
                    assert(fwrite(record, sizeof record, 1, out) == 1);
                    ++cases;
                }
    /* Rejected low-halfword IDs take the retail seven-instruction path. */
    const uint32_t rejected = 0xf2000003;
    {
        ship_psyz_clock_reset();
        assert(GetRCnt(rejected) == 0 && ship_psyz_clock()->ticks == 7);
    }
    CheckCrossedInterrupts();
    puts("SDK GetRCnt: IRQs before/after sampling and critical-section latching passed");
    assert(fclose(out) == 0);
    printf("SDK GetRCnt: %u retail sample/return cases; rejected-ID return timing passed\n", cases);
    return 0;
}
