/* Independent expected values, not a shared runtime counter implementation.
 * https://psx-spx.consoledev.net/timers/: target is observable; target reset
 * holds zero for two source-clock positions (target=1: 0,0,1,0,0,1,...). */
#include "wipe/gpu.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <kernel.h>
#include <libapi.h>
#include "pal.h"
static unsigned dot_irqs;
static uint64_t dot_irq_tick;
static long on_dot_irq(void)
{
    ++dot_irqs;
    dot_irq_tick = ship_psyz_clock()->ticks;
    return 0;
}

static void begin(unsigned timer, uint16_t target, int system, int gate, uint32_t video)
{
    gpu_gp1(0);
    gpu_gp1(video);
    ship_psyz_clock_reset();
    assert(SetRCnt(0xf2000000u + timer, target, 0x2000 | system | (gate ? 0x10 : 0)));
}

static uint16_t sample(unsigned timer, uint64_t ticks)
{
    ship_psyz_advance_to(ticks);
    return ship_psyz_counter_read(timer);
}

static void finish(void)
{
}

static void expect(FILE *out, unsigned timer, uint64_t tick, uint16_t wanted)
{
    uint16_t actual = sample(timer, tick);
    if (actual != wanted) {
        fprintf(stderr, "counter %u tick %llu: got %u, expected %u\n",
            timer, (unsigned long long)tick, actual, wanted);
        assert(actual == wanted);
    }
    assert(fwrite(&actual, sizeof actual, 1, out) == 1);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *out = fopen(argv[1], "wb");
    assert(out);
    static const uint64_t edges[4][10] = {
        {0,1,2,3,4,5,6,7,8,9},
        {0,6,11,16,21,26,31,36,41,46},
        {0,2169,4337,6505,8673,10842,13010,15178,17346,19515},
        {0,8,16,24,32,40,48,56,64,72},
    };
    static const uint16_t targets[4] = {0,1,3,65535};
    static const uint16_t expected[4][10] = {
        {0,0,0,0,0,0,0,0,0,0},
        {0,0,1,0,0,1,0,0,1,0},
        {0,0,1,2,3,0,0,1,2,3},
        {0,0,1,2,3,4,5,6,7,8},
    };
    for (unsigned timer = 0; timer < 3; ++timer)
        for (unsigned system = 0; system < 2; ++system)
            for (unsigned target = 0; target < 4; ++target) {
                begin(timer, targets[target], system, 0, 0x08000009);
                unsigned source = system ? 0 : timer + 1;
                for (unsigned i = 0; i < 10; ++i) {
                    uint16_t actual = sample(timer, edges[source][i]);
                    if (actual != expected[target][i]) {
                        fprintf(stderr, "counter %u source %u target %u tick %llu: got %u, expected %u\n",
                            timer, source, targets[target], (unsigned long long)edges[source][i],
                            actual, expected[target][i]);
                        return 1;
                    }
                    assert(fwrite(&actual, sizeof actual, 1, out) == 1);
                }
                finish();
            }
    /* At two PAL scanline boundaries: floor dots/line except 320's 425.75
     * rounds up. NTSC output on a PAL console retains the PAL oscillator. */
    static const uint32_t modes[] = {0x08000008,0x08000009,0x08000048,0x0800000a,0x0800000b,0x08000001};
    static const uint16_t dots[] = {679,851,971,1361,1701,851};
    for (unsigned i = 0; i < sizeof modes / sizeof *modes; ++i) {
        begin(0, 65535, 0, 0, modes[i]);
        expect(out, 0, i == 5 ? 4346 : 4337, dots[i]);
        finish();
    }
    /* Target 425 crosses the rounded-up PAL 320-dot line boundary. The
     * second IRQ must use the next line's phase, not 427*8 GPU ticks. */
    begin(0, 425, 0, 0, 0x08000009);
    assert(SetRCnt(0xf2000000u, 425, 0x1000));
    long event = OpenEvent(RCntCNT0, EvSpINT, EvMdINTR, on_dot_irq);
    assert(event != -1 && EnableEvent(event) && StartRCnt(RCntCNT0));
    expect(out, 0, 2168, 424);
    assert(!dot_irqs);
    expect(out, 0, 2169, 425);
    assert(dot_irqs == 1 && dot_irq_tick == 2169);
    expect(out, 0, 4341, 424);
    expect(out, 0, 4342, 425);
    assert(dot_irqs == 2 && dot_irq_tick == 4342);
    assert(CloseEvent(event));
    finish();
    begin(2, 65535, 0, 0, 0x08000009);
    expect(out, 2, 17, 1);
    ResetRCnt(0xf2000002u);
    expect(out, 2, 23, 0);
    expect(out, 2, 24, 0);
    expect(out, 2, 32, 1);
    finish();
    for (unsigned timer = 0; timer < 2; ++timer) {
        begin(timer, 3, 1, 1, 0x08000009);
        uint64_t edge = timer ? 160449 : 539;
        expect(out, timer, edge - 1, 0);
        expect(out, timer, edge, 0);
        expect(out, timer, edge + 1, 0);
        expect(out, timer, edge + 2, 1);
        expect(out, timer, edge + 3, 2);
        expect(out, timer, edge + 4, 3);
        expect(out, timer, edge + 5, 0);
        finish();
    }
    begin(0, 65535, 1, 0, 0x08000009);
    expect(out, 0, 65535, 65534);
    expect(out, 0, 65536, 65535);
    expect(out, 0, 65537, 0);
    expect(out, 0, 65538, 0);
    expect(out, 0, 65539, 1);
    finish();
    assert(fclose(out) == 0);
    puts("counter boundaries: 273 independent source/reset/target/gate expectations");
    return 0;
}
