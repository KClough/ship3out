/* Retail libspu transfer closure. Game-code notice: src/modern/UPSTREAM_NOTICE.
 * 80165bc0 is mislabeled SpuRead in the reconstruction: 8016b4e4 selects
 * _spu_t(1), DMA CHCR=01000201, i.e. HOST -> SPU. Expose that contract as
 * the SDK's SpuWrite, never redefine native SpuRead to reverse its direction. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <libapi.h>
#include <libetc.h>
#include <libspu.h>
#include "libspu_private.h"
#include "spu_dma.h"
#include "pal.h"
#include "wipe/spu.h"
#include "../../third_party/psyz/psyz/src/internal.h"

int _spu_transMode;
int _spu_trans_mode;
int _spu_inTransfer = 1;
s32 _spu_EVdma;
s32 _spu_isCalled;
void (* volatile _spu_transferCallback)(void);

/* Preserve retail raw mode as well as its normalized hardware selection. */
long SpuSetTransferMode(long mode)
{
    uint32_t value = (uint32_t)mode;
    ship_psyz_advance_by(value == 0 ? 4 : value == 1 ? 7 : 5);
    _spu_trans_mode = (int32_t)value;
    ship_psyz_advance_by(2);
    ship_psyz_atomic_begin();
    ship_psyz_advance_by(1);
    _spu_transMode = value == 1u;
    ship_psyz_advance_by(1);
    ship_psyz_atomic_end();
    return value == 1u;
}

#include "s_stc.c"

void _spu_Fw1ts(void)
{
    /* Original 8016b6f8..8016b750: 5 setup + 60*11 body + 61*5 tests
     * + 2 return instructions = 972 logical instruction ticks. This is only that
     * explicit SDK wait, not a whole-call or physical DMA latency model. */
    ship_psyz_advance_by(970);
    ship_psyz_advance_atomic(2);
}

void _spu_FiDMA(void)
{
    ship_psyz_advance_by(5);
    ship_psyz_advance_atomic(2);
    _spu_Fw1ts();
    ship_psyz_advance_by(3);
    uint16_t control = spu_read_reg(0x1f801daau);
    ship_psyz_advance_by(3);
    spu_write_reg(0x1f801daau, control & 0xffcfu);
    ship_psyz_advance_by(1);
    unsigned retries = 0;
    while (spu_read_reg(0x1f801daau) & 0x30u) {
        if (++retries >= 0xf01u) break;
        ship_psyz_advance_by(retries == 1 ? 9 : 8);
    }
    ship_psyz_advance_by(5);
    ship_psyz_advance_by(3);
    void (*callback)(void) = _spu_transferCallback;
    if (callback) {
        ship_psyz_advance_by(5);
        ship_psyz_advance_atomic(2);
        callback();
        ship_psyz_advance_atomic(2);
    } else {
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_by(1);
        ship_psyz_advance_atomic(2);
        DeliverEvent(0xf0000009u, 0x20u);
        ship_psyz_advance_by(3);
    }
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
}

void SpuStart(void)
{
    ship_psyz_advance_by(1);
    const bool called = _spu_isCalled != 0;
    ship_psyz_advance_by(2);
    if (called) {
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_by(2);
        ship_psyz_advance_atomic(2);
        return;
    }
    ship_psyz_advance_by(4);
    ship_psyz_atomic_begin();
    ship_psyz_advance_by(1); _spu_isCalled = 1;
    ship_psyz_advance_by(1);
    ship_psyz_atomic_end();
    ship_psyz_advance_by(1); EnterCriticalSection();
    ship_psyz_advance_by(1);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(3);
    DMACallback(4, _spu_FiDMA);
    ship_psyz_advance_by(49);
    ship_psyz_advance_by(6);
    s32 event = (s32)OpenEvent(0xf0000009u, 0x20, 0x2000, NULL);
    ship_psyz_advance_by(3);
    ship_psyz_advance_by(2);
    ship_psyz_atomic_begin();
    ship_psyz_advance_by(1); _spu_EVdma = event;
    ship_psyz_advance_by(1);
    ship_psyz_atomic_end();
    EnableEvent(_spu_EVdma);
    ship_psyz_advance_by(3);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(2); ExitCriticalSection();
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
}

void _spu_FwriteByIO(unsigned char *source, u_long size)
{
    ship_psyz_advance_by(11);
    uint16_t saved_status = spu_read_reg(0x1f801daeu) & 0x7ffu;
    ship_psyz_advance_by(2);
    spu_write_reg(0x1f801da6u, _spu_tsa);
    ship_psyz_advance_by(1);
    ship_psyz_advance_atomic(2);
    _spu_Fw1ts();
    ship_psyz_advance_by(2);
    while (size != 0) {
        uint32_t chunk = size < 65u ? size : 64u;
        ship_psyz_advance_by(size < 65u ? 3 : 2);
        ship_psyz_advance_by(4);
        for (uint32_t offset = 0; offset < chunk; offset += 2) {
            /* The original halfword loop reads padding for odd byte counts. */
            uint16_t word = (uint16_t)source[0] | ((uint16_t)source[1] << 8);
            source += 2;
            ship_psyz_advance_by(3);
            spu_write_reg(0x1f801da8u, word);
            ship_psyz_advance_by(2);
            if (offset + 2 < chunk) ship_psyz_advance_atomic(2);
            else ship_psyz_advance_by(2);
        }
        ship_psyz_advance_by(3);
        uint16_t control = spu_read_reg(0x1f801daau);
        ship_psyz_advance_by(4);
        ship_psyz_atomic_begin();
        ship_psyz_advance_by(1);
        spu_write_reg(0x1f801daau, (control & 0xffcfu) | 0x10u);
        ship_psyz_advance_by(1);
        ship_psyz_atomic_end();
        _spu_Fw1ts();
        ship_psyz_advance_by(3);
        unsigned retries = 0;
        while (spu_read_reg(0x1f801daeu) & 0x400u) {
            if (++retries > 0xf00u) {
                printf("SPU:T/O [%s]\n", "wait (wrdy H -> L)");
                break;
            }
            ship_psyz_advance_by(retries == 1 ? 12 : 11);
        }
        ship_psyz_advance_by(3);
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_atomic(2);
        size -= chunk;
        _spu_Fw1ts();
        ship_psyz_advance_atomic(2);
        _spu_Fw1ts();
        if (size) ship_psyz_advance_atomic(2);
        else ship_psyz_advance_by(2);
    }
    ship_psyz_advance_by(3);
    uint16_t control = spu_read_reg(0x1f801daau);
    ship_psyz_advance_by(3);
    spu_write_reg(0x1f801daau, control & 0xffcfu);
    ship_psyz_advance_by(1);
    unsigned retries = 0;
    while ((spu_read_reg(0x1f801daeu) & 0x7ffu) != saved_status) {
        if (++retries > 0xf00u) {
            printf("SPU:T/O [%s]\n", "wait (dmaf clear/W)");
            break;
        }
        ship_psyz_advance_by(retries == 1 ? 12 : 11);
    }
    ship_psyz_advance_by(3);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(5);
    ship_psyz_advance_atomic(2);
}

/* The three selected _spu_t operations own their bodies, not their callers'
 * argument preparation or jal pairs. DMA4 delivery owns additional work. */
void ship_psyz_spu_dma_address(uint32_t address)
{
    ship_psyz_advance_by(23);
    _spu_tsa = (uint16_t)(address >> _spu_mem_mode_plus);
    ship_psyz_advance_by(1);
    spu_write_reg(0x1f801da6u, _spu_tsa);
    ship_psyz_advance_by(5);
    ship_psyz_advance_atomic(2);
}

void ship_psyz_spu_dma_mode(void)
{
    ship_psyz_advance_by(15);
    unsigned retries = 0;
    while (spu_read_reg(0x1f801da6u) != _spu_tsa) {
        if (++retries > 0xf00u) return;
        ship_psyz_advance_by(retries == 1 ? 9 : 7);
    }
    ship_psyz_advance_by(8);
    uint16_t control = spu_read_reg(0x1f801daau);
    ship_psyz_advance_by(4);
    spu_write_reg(0x1f801daau, (control & 0xffcfu) | 0x20u);
    ship_psyz_advance_by(5);
    ship_psyz_advance_atomic(2);
}

void ship_psyz_spu_dma_write(const uint8_t *source, uint32_t size)
{
    ship_psyz_advance_by(26);
    unsigned retries = 0;
    while ((spu_read_reg(0x1f801daau) & 0x30u) != 0x20u) {
        if (++retries > 0xf00u) return;
        ship_psyz_advance_by(8);
    }
    ship_psyz_advance_by(53);
    uint32_t transferred = ((size + 63u) / 64u) * 64u;
    ship_psyz_atomic_begin();
    if (transferred)
        spu_write_ram(spu_transfer_addr(), source, transferred);
    spu_transfer_done(transferred);
    Psyz_KernelDmaComplete(4);
    ship_psyz_advance_by(1);
    ship_psyz_atomic_end();
    ship_psyz_advance_by(3);
    ship_psyz_advance_atomic(2);
}

u_long SpuWrite(u_char *addr, u_long size)
{
    uint32_t bytes = (uint32_t)size;
    bool clamped = bytes > 0x7eff0u;
    if (clamped) bytes = 0x7eff0u;
    ship_psyz_advance_by(clamped ? 10 : 8);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(7);
    if (_spu_transMode) {
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_by(1);
        ship_psyz_advance_atomic(2);
        _spu_FwriteByIO(addr, bytes);
        ship_psyz_advance_by(4);
        ship_psyz_advance_atomic(2);
    } else {
        ship_psyz_advance_by(7);
        uint32_t address = (uint32_t)_spu_tsa << _spu_mem_mode_plus;
        ship_psyz_advance_atomic(2);
        ship_psyz_spu_dma_address(address);
        ship_psyz_advance_atomic(2);
        ship_psyz_spu_dma_mode();
        ship_psyz_advance_by(2);
        ship_psyz_advance_atomic(2);
        ship_psyz_spu_dma_write(addr, bytes);
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_by(3);
        ship_psyz_advance_atomic(2);
    }
    ship_psyz_advance_by(1);
    bool callback = _spu_transferCallback != NULL;
    ship_psyz_advance_by(2);
    if (callback) {
        ship_psyz_advance_atomic(2);
    } else {
        ship_psyz_advance_by(3);
        _spu_inTransfer = 0;
        ship_psyz_advance_by(1);
    }
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    return bytes;
}

long SpuIsTransferCompleted(long flag)
{
    if (_spu_trans_mode == 1 || _spu_inTransfer == 1)
        return 1;
    long result = TestEvent(_spu_EVdma);
    if ((uint32_t)flag == 1) {
        /* Repeat 80166820..80166834: six caller instructions plus three
         * in the TestEvent stub = nine logical instruction ticks, excluding
         * BIOS-vector dispatch. Service real deadlines, never a guessed
         * delay or an entire field. Repeated polls only. */
        while (result == 0) {
            ship_psyz_advance_to(ship_psyz_clock()->ticks + 9u);
            result = TestEvent(_spu_EVdma);
        }
        _spu_inTransfer = 1;
        return 1;
    }
    if (result == 1)
        _spu_inTransfer = 1;
    return result;
}
