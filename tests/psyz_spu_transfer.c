/* Native DMA/PIO transfers against recorded SDK results. The reference fixture
 * invoked the SDK DMA callback explicitly; test M's real IRQ delivery
 * independently. This does not establish retail IRQ timing or full audio parity. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wipe/spu.h"
#include <kernel.h>
#include <libapi.h>
#include <libetc.h>
#include <libspu.h>
#include "libspu_private.h"
#include "pal.h"
#define BASE 0x1f801c00u
#define RETURN_PC 0x80001000u
#define CALLBACK_PC 0x80001004u
#define SOURCE 0x80010000u
#define SOURCE_SIZE 0x7f000u
#define RAM_SIZE 0x80000u

static FILE *output;
static uint8_t *source, *ram;
static unsigned cases, callbacks;
static uint16_t callback_control;
static void on_callback(void)
{
    ++callbacks;
    callback_control = spu_read_reg(BASE + 0x1aa);
}
static void emit(uint32_t word)
{
    for (unsigned i = 0; i < 4; ++i)
        assert(fputc((word >> (i * 8)) & 255u, output) != EOF);
}
static uint32_t mode(uint32_t value)
{
    return (uint32_t)SpuSetTransferMode((int32_t)value);
}
static uint32_t completed(uint32_t flag)
{
    return (uint32_t)SpuIsTransferCompleted((int32_t)flag);
}
static void snapshot(void)
{
    emit(callbacks); emit(callback_control); emit(spu_transfer_addr());
    emit((uint32_t)_spu_trans_mode); emit((uint32_t)_spu_transMode); emit((uint32_t)_spu_inTransfer);
    emit(_spu_tsa);
    for (unsigned i = 0; i < 256; ++i) emit(spu_read_reg(BASE + i * 2));
    spu_read_ram(0, ram, RAM_SIZE);
    assert(fwrite(ram, RAM_SIZE, 1, output) == 1);
}
static void begin(uint32_t selected, uint32_t address, bool callback)
{
    ++cases;
    spu_reset();
    for (unsigned i = 0; i < RAM_SIZE; ++i) ram[i] = (uint8_t)(i * 19u + (i >> 9) + 0x35u);
    spu_write_ram(0, ram, RAM_SIZE);
    spu_write_reg(BASE + 0x1aa, 0xc00f);
    callbacks = 0; callback_control = 0;
    _spu_inTransfer = 0;
    SpuSetTransferCallback(callback ? on_callback : NULL);
    TestEvent(_spu_EVdma);
    assert(SpuSetTransferStartAddr(address) == ((address + 7u) & ~7u));
    assert(mode(selected) == (selected == 1));
}
static void transfer_case(uint32_t selected, uint32_t bytes, uint32_t address, bool callback)
{
    begin(selected, address, callback);
    emit(selected); emit(bytes); emit(address); emit(callback);
    uint32_t clamped = bytes > 0x7eff0u ? 0x7eff0u : bytes;
    /* This no-HAL component fixture delivers the original handler below. */
    EnterCriticalSection();
    uint64_t ticks = ship_psyz_clock()->ticks;
    uint32_t result = SpuWrite(source, bytes);
    emit((uint32_t)(ship_psyz_clock()->ticks - ticks));
    assert(result == clamped); emit(result);
    snapshot();
    assert(completed(0) == (selected == 1));
    if (selected != 1) {
        ticks = ship_psyz_clock()->ticks;
        ExitCriticalSection(); /* real latched DMA4 -> SDK handler */
        emit((uint32_t)(ship_psyz_clock()->ticks - ticks));
    } else {
        ExitCriticalSection();
    }
    assert(callbacks == (unsigned)(callback && selected != 1));
    if (callbacks) assert((callback_control & 0x30u) == 0);
    snapshot();
    uint32_t expected = selected == 1 || !callback;
    assert(completed(0) == expected);
    assert(completed(2) == expected);
    if (expected) assert(completed(1) == 1);
    for (unsigned i = 0; i < SOURCE_SIZE; ++i)
        assert(source[i] == (uint8_t)(i * 13u + (i >> 7) + 0x57u));
}
static unsigned interrupt_order;
static void finish_from_timer(void)
{
    assert(interrupt_order++ == 0);
    DeliverEvent(0xf0000009u, 0x20u);
    StopRCnt(0xf2000002u);
}
static void native_delivery_cases(void)
{
    /* A blocking poll must service a real timer deadline, not return early.
     * This checks native scheduling, not the retail loop's instruction cost. */
    _spu_inTransfer = 0;
    SpuSetTransferMode(0);
    TestEvent(_spu_EVdma);
    interrupt_order = 0;
    /* Use the kernel's actual counter IRQ callback, with no host timers. */
    InterruptCallback(6, finish_from_timer);
    assert(SetRCnt(RCntCNT2, 5, RCntMdSC | RCntMdINTR));
    assert(StartRCnt(0xf2000002u));
    uint64_t ticks = ship_psyz_clock()->ticks;
    assert(SpuIsTransferCompleted(1) == 1);
    assert(interrupt_order == 1 && ship_psyz_clock()->ticks > ticks);
    assert((ship_psyz_clock()->ticks - ticks) % 9 == 0);
    InterruptCallback(6, NULL);
    /* No synthetic callback is needed for an ordinary unmasked upload. */
    begin(0, 0x1010, false);
    assert(SpuWrite(source, 16) == 16 && SpuIsTransferCompleted(1) == 1);
    begin(0, 0x1010, true);
    assert(SpuWrite(source, 16) == 16 && callbacks == 1);
    assert(SpuIsTransferCompleted(0) == 0); /* callback branch delivers no event */
    SpuSetTransferCallback(NULL);
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    output = fopen(argv[1], "wb"); assert(output);
    source = malloc(SOURCE_SIZE); ram = malloc(RAM_SIZE);
    assert(source && ram);
    for (unsigned i = 0; i < SOURCE_SIZE; ++i) source[i] = (uint8_t)(i * 13u + (i >> 7) + 0x57u);
    if (sizeof(void *) > 4) assert((uintptr_t)source > UINT32_MAX);
    ship_psyz_clock_reset();
    SpuStart();
    assert(_spu_isCalled == 1 && DMACallback(4, _spu_FiDMA) == (void *)_spu_FiDMA);
    int event = _spu_EVdma;
    SpuStart(); assert(_spu_EVdma == event);
    const uint32_t sizes[] = {0,1,2,7,8,15,16,17,63,64,65,127,128,129,1025};
    const uint32_t modes[] = {0,1,2,UINT32_MAX};
    for (unsigned m = 0; m < 4; ++m)
        for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i)
            transfer_case(modes[m], sizes[i], 0x1011, (i & 1) != 0);
    transfer_case(0, 0x7eff0, 0x1010, false);
    transfer_case(0, UINT32_MAX, 0x1010, false);
    transfer_case(0, 129, 0x7fff8, true);
    transfer_case(1, 65, 0x7fff8, true);
    unsigned compared = cases;
    native_delivery_cases();
    assert(fclose(output) == 0);
    free(source); free(ram);
    printf("spu transfer: %u retail/native upload sequences; original wait=972, repeated poll=9 ticks\n", compared);
    return 0;
}
