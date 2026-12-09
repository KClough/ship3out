/* Retail reverb frontend: 801656e0 and 80166480.
 * Game-code notice: src/modern/UPSTREAM_NOTICE.
 * The unchanged PSY-Z parameter tables retain decomp/LICENSE. */
#include <stdbool.h>
#include <stdint.h>
#include <libapi.h>
#include <libspu.h>
#include "libspu_private.h"
#include "spu_dma.h"
#include "pal.h"
#include "wipe/spu.h"

#undef SPUW
#define SPUW(field, value) \
    spu_write_reg(0x1f801c00u + offsetof(SPU_RXX, field), (uint16_t)(value))

SpuReverbAttr _spu_rev_attr;
#include "s_rmp.c"

/* Caller work is independent of work retired by nested SDK/IRQ calls. */
static void reverb_time(uint32_t *paid, uint32_t work)
{
    ship_psyz_advance_by(work - *paid);
    *paid = work;
}

void _spu_setReverbAttr(struct rev_param_entry *attr)
{
    uint32_t mask = attr->flags, work = 3, paid = 0;
#define FIELD(index, field) do { \
    work += mask ? ((index) >= 16 && (index) < 31 ? 5 : 4) : 2; \
    if (!mask || (mask & (1u << (index)))) { \
        work += 5; \
        reverb_time(&paid, work - 1); \
        SPUW(field, attr->field); \
    } \
} while (0)
    FIELD(0, dAPF1); FIELD(1, dAPF2); FIELD(2, vIIR);
    FIELD(3, vCOMB1); FIELD(4, vCOMB2); FIELD(5, vCOMB3);
    FIELD(6, vCOMB4); FIELD(7, vWALL); FIELD(8, vAPF1);
    FIELD(9, vAPF2); FIELD(10, mLSAME); FIELD(11, mRSAME);
    FIELD(12, mLCOMB1); FIELD(13, mRCOMB1); FIELD(14, mLCOMB2);
    FIELD(15, mRCOMB2); FIELD(16, dLSAME); FIELD(17, dRSAME);
    FIELD(18, mLDIFF); FIELD(19, mRDIFF); FIELD(20, mLCOMB3);
    FIELD(21, mRCOMB3); FIELD(22, mLCOMB4); FIELD(23, mRCOMB4);
    FIELD(24, dLDIFF); FIELD(25, dRDIFF); FIELD(26, mLAPF1);
    FIELD(27, mRAPF1); FIELD(28, mLAPF2); FIELD(29, mRAPF2);
    FIELD(30, vLIN); FIELD(31, vRIN);
#undef FIELD
    reverb_time(&paid, work);
    ship_psyz_advance_atomic(2);
}

long SpuSetReverb(long on_off)
{
    uint32_t mode = (uint32_t)on_off;
    ship_psyz_advance_by(5);
    bool enabled = false, change = true;
    if (mode == 0) {
        ship_psyz_advance_by(3);
    } else {
        ship_psyz_advance_by(3);
        if (mode != 1) {
            ship_psyz_advance_atomic(2);
            change = false;
        } else {
            ship_psyz_advance_by(5);
            enabled = true;
            if (_spu_rev_reserve_wa != 1) {
                ship_psyz_advance_by(2);
                unsigned address = (uint32_t)_spu_rev_offsetaddr;
                ship_psyz_advance_atomic(2);
                enabled = !_SpuIsInAllocateArea_(address);
                ship_psyz_advance_by(2);
            }
            ship_psyz_advance_by(3);
        }
    }
    if (change) {
        uint16_t control = spu_read_reg(0x1f801daau);
        ship_psyz_advance_by(2);
        _spu_rev_flag = enabled;
        if (enabled) {
            ship_psyz_advance_by(2);
        } else {
            ship_psyz_advance_by(1);
            ship_psyz_advance_atomic(2);
        }
        spu_write_reg(0x1f801daau, enabled ? control | 0x80u : control & 0xff7fu);
        ship_psyz_advance_by(1);
    }
    ship_psyz_advance_by(1);
    long result = _spu_rev_flag;
    ship_psyz_advance_by(3);
    ship_psyz_advance_atomic(2);
    return result;
}

u_long SpuSetReverbVoice(long on_off, u_long voice_bit)
{
    uint32_t paid = 5, mode = (uint32_t)on_off, bits = (uint32_t)voice_bit;
    ship_psyz_advance_by(3);
    ship_psyz_advance_atomic(2);
    bool queued = (_spu_env & 1) != 0;
    reverb_time(&paid, queued ? 16 : 18);
    uint16_t high = queued ? _spu_RQ[9] : spu_read_reg(0x1f801d9au);
    reverb_time(&paid, queued ? 19 : 21);
    uint16_t low = queued ? _spu_RQ[8] : spu_read_reg(0x1f801d98u);
    uint32_t result = low | ((uint32_t)(high & 0xffu) << 16);
    uint32_t total = queued ? 38 : 40;
    if (mode == 0 || mode == 1 || mode == 8) {
        if (queued) {
            reverb_time(&paid, mode == 0 ? 44 : mode == 1 ? 38 : 41);
            _spu_RQ[8] = mode == 0 ? _spu_RQ[8] & ~bits :
                mode == 1 ? _spu_RQ[8] | bits : bits;
            reverb_time(&paid, mode == 0 ? 52 : mode == 1 ? 45 : 44);
            uint16_t upper = (bits >> 16) & 0xffu;
            _spu_RQ[9] = mode == 0 ? _spu_RQ[9] & ~upper :
                mode == 1 ? _spu_RQ[9] | upper : upper;
            reverb_time(&paid, mode == 0 ? 58 : mode == 1 ? 51 : 52);
            _spu_RQmask |= 8;
            total = mode == 0 ? 74 : mode == 1 ? 66 : 65;
        } else {
            if (mode != 8) {
                reverb_time(&paid, mode == 0 ? 42 : 37);
                low = spu_read_reg(0x1f801d98u);
            }
            reverb_time(&paid, mode == 0 ? 47 : mode == 1 ? 40 : 44);
            spu_write_reg(0x1f801d98u, mode == 0 ? low & ~bits :
                mode == 1 ? low | bits : bits);
            if (mode != 8) {
                reverb_time(&paid, mode == 0 ? 50 : 42);
                high = spu_read_reg(0x1f801d9au);
            }
            reverb_time(&paid, mode == 0 ? 53 : mode == 1 ? 45 : 47);
            uint16_t upper = (bits >> 16) & 0xffu;
            spu_write_reg(0x1f801d9au, mode == 0 ? high & ~upper :
                mode == 1 ? high | upper : upper);
            total = mode == 0 ? 68 : 59;
        }
        result = mode == 0 ? result & ~(bits & 0xffffffu) :
            mode == 1 ? result | (bits & 0xffffffu) : bits & 0xffffffu;
    }
    reverb_time(&paid, total - 6);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    return result;
}

long SpuSetReverbModeParam(SpuReverbAttr *attr)
{
    struct rev_param_entry entry = {0};
    uint32_t mask = attr->mask, work = 21, paid = 0;
    bool all = mask == 0;
    bool set_mode = false, set_delay = false, set_feedback = false;
    bool clear_area = false, was_enabled = false;
    if (all || (work += 3, mask & SPU_REV_MODE)) {
        uint32_t mode = (uint32_t)attr->mode;
        work += 5;
        if (mode & SPU_REV_MODE_CLEAR_WA) {
            mode &= ~SPU_REV_MODE_CLEAR_WA;
            clear_area = true;
            work += 3;
        }
        work += 3;
        if (mode >= SPU_REV_MODE_MAX) {
            reverb_time(&paid, work);
            ship_psyz_advance_atomic(2);
            ship_psyz_advance_by(10);
            ship_psyz_advance_atomic(2);
            return -1;
        }
        work += 6;
        reverb_time(&paid, work);
        bool inside = _SpuIsInAllocateArea_((unsigned)_spu_rev_startaddr[mode]);
        work += 2;
        if (inside) {
            reverb_time(&paid, work);
            ship_psyz_advance_atomic(2);
            ship_psyz_advance_by(10);
            ship_psyz_advance_atomic(2);
            return -1;
        }
        set_mode = true;
        work += 18;
        reverb_time(&paid, work - 15);
        _spu_rev_attr.mode = (int)mode;
        reverb_time(&paid, work - 1);
        _spu_rev_offsetaddr = _spu_rev_startaddr[mode];
        entry = _spu_rev_param[mode];
        work += 6 * 68 + 6;
        work += mode == SPU_REV_MODE_ECHO ? 4 : mode == SPU_REV_MODE_DELAY ? 5 : 8;
        reverb_time(&paid, work);
        _spu_rev_attr.delay = mode == SPU_REV_MODE_ECHO || mode == SPU_REV_MODE_DELAY ? 127 : 0;
        _spu_rev_attr.feedback = mode == SPU_REV_MODE_ECHO ? 127 : 0;
    }
    work += 2;
    if (all || (work += 2, mask & SPU_REV_DELAYTIME)) {
        int mode = _spu_rev_attr.mode;
        work += 6;
        if (mode < 9 && (work += 2, mode >= 7)) {
            set_delay = true;
            work += 2;
            if (!set_mode) {
                entry = _spu_rev_param[mode];
                entry.flags = 0x0c011c00u;
                work += 11 + 6 * 68 + 3;
            }
            work += 38;
            reverb_time(&paid, work - 28);
            _spu_rev_attr.delay = attr->delay;
            /* Keep MIPS's low 32 bits before signed division on either width. */
            int32_t first = (int32_t)((uint32_t)attr->delay << 13) / 127;
            int32_t scaled = (int32_t)((uint32_t)attr->delay << 12) / 127;
            entry.mLSAME = (uint16_t)(first - entry.dAPF1);
            entry.mRSAME = (uint16_t)(scaled - entry.dAPF2);
            entry.mLCOMB1 = (uint16_t)(entry.mRCOMB1 + scaled);
            entry.dLSAME = (uint16_t)(entry.dRSAME + scaled);
            entry.mLAPF1 = (uint16_t)(entry.mLAPF2 + scaled);
            entry.mRAPF1 = (uint16_t)(entry.mRAPF2 + scaled);
        }
    }
    work += 2;
    if (all || (work += 2, mask & SPU_REV_FEEDBACK)) {
        int mode = _spu_rev_attr.mode;
        work += 6;
        if (mode < 9 && (work += 2, mode >= 7)) {
            set_feedback = true;
            work += 2;
            if (!set_mode) {
                work += 2;
                if (set_delay) {
                    entry.flags |= SPU_REV_ATTR_VWALL;
                    work += 4;
                } else {
                    entry = _spu_rev_param[mode];
                    entry.flags = SPU_REV_ATTR_VWALL;
                    work += 10 + 6 * 68 + 3;
                }
            }
            work += 15;
            reverb_time(&paid, work - 7);
            _spu_rev_attr.feedback = attr->feedback;
            entry.vWALL = (uint16_t)((int32_t)((uint32_t)attr->feedback * 0x8100u) / 127);
        }
    }
    work += 2;
    if (set_mode) {
        reverb_time(&paid, work + 3);
        was_enabled = (spu_read_reg(0x1f801daau) & 0x80u) != 0;
        work += 9;
        if (was_enabled) {
            reverb_time(&paid, work);
            uint16_t control = spu_read_reg(0x1f801daau);
            reverb_time(&paid, work + 3);
            ship_psyz_atomic_begin();
            ship_psyz_advance_by(1);
            spu_write_reg(0x1f801daau, control & 0xff7fu);
            ship_psyz_advance_by(1);
            ship_psyz_atomic_end();
            work += 5;
            paid = work;
        }
        reverb_time(&paid, work + 3);
        SPUW(rev_vol.left, 0);
        reverb_time(&paid, work + 4);
        SPUW(rev_vol.right, 0);
        reverb_time(&paid, work + 7);
        _spu_rev_attr.depth.left = 0;
        reverb_time(&paid, work + 8);
        _spu_rev_attr.depth.right = 0;
        work += 9;
    } else {
        work += 2;
        if (all || (work += 2, mask & SPU_REV_DEPTHL)) {
            reverb_time(&paid, work + 4);
            SPUW(rev_vol.left, attr->depth.left);
            reverb_time(&paid, work + 7);
            _spu_rev_attr.depth.left = attr->depth.left;
            work += 8;
        }
        work += 2;
        if (all || (work += 2, mask & SPU_REV_DEPTHR)) {
            reverb_time(&paid, work + 4);
            SPUW(rev_vol.right, attr->depth.right);
            reverb_time(&paid, work + 8);
            _spu_rev_attr.depth.right = attr->depth.right;
            work += 9;
        }
    }
    work += 2;
    if (!set_mode) {
        work += 2;
        if (!set_delay) work += 2;
    }
    if (set_mode || set_delay || set_feedback) {
        work += 2;
        reverb_time(&paid, work);
        _spu_setReverbAttr(&entry);
    }
    work += 4;
    if (clear_area) {
        work += 4;
        reverb_time(&paid, work);
        SpuClearReverbWorkArea(_spu_rev_attr.mode);
    }
    work += 2;
    if (set_mode) {
        work += 4;
        reverb_time(&paid, work);
        ship_psyz_advance_by(6);
        ship_psyz_atomic_begin();
        ship_psyz_advance_by(1);
        SPUW(rev_work_addr, _spu_rev_offsetaddr);
        ship_psyz_advance_by(1);
        ship_psyz_atomic_end();
        ship_psyz_advance_atomic(2);
        work += 2;
        if (was_enabled) {
            reverb_time(&paid, work + 3);
            uint16_t control = spu_read_reg(0x1f801daau);
            reverb_time(&paid, work + 6);
            spu_write_reg(0x1f801daau, control | 0x80u);
            work += 8;
        }
    } else {
        work += 1;
    }
    reverb_time(&paid, work + 10);
    ship_psyz_advance_atomic(2);
    return 0;
}

long SpuClearReverbWorkArea(long mode)
{
    uint32_t selected = (uint32_t)mode, work = 13, paid = 0;
    if (selected >= SPU_REV_MODE_MAX) {
        reverb_time(&paid, work);
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_by(7);
        ship_psyz_advance_atomic(2);
        return -1;
    }
    work += 7;
    reverb_time(&paid, work);
    bool inside = _SpuIsInAllocateArea_((unsigned)_spu_rev_startaddr[selected]);
    work += 2;
    if (inside) {
        reverb_time(&paid, work);
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_by(7);
        ship_psyz_advance_atomic(2);
        return -1;
    }
    work += 2 + (selected == SPU_REV_MODE_OFF ? 7 : 6);
    uint32_t address = selected == SPU_REV_MODE_OFF ? 0xfff0u : (uint32_t)_spu_rev_startaddr[selected];
    uint32_t remaining = (0x10000u - address) << _spu_mem_mode_plus;
    address <<= _spu_mem_mode_plus;
    reverb_time(&paid, work + 1);
    int saved_mode = _spu_transMode;
    work += 5;
    if (saved_mode == 1) {
        reverb_time(&paid, work + 1);
        _spu_transMode = 0;
        work += 3;
    }
    reverb_time(&paid, work + 1);
    void (*callback)(void) = _spu_transferCallback;
    work += 5;
    if (callback) {
        work += 6;
        reverb_time(&paid, work - 1);
        _spu_transferCallback = NULL;
    }
    static const uint8_t zeroes[1024];
    work += 1;
    for (;;) {
        bool last = remaining <= sizeof zeroes;
        uint32_t chunk = last ? remaining : sizeof zeroes;
        work += 2 + (last ? 2 : 0);
        reverb_time(&paid, work + 1);
        ship_psyz_advance_atomic(2);
        work += 3; paid = work;
        ship_psyz_spu_dma_address(address);
        ship_psyz_advance_atomic(2);
        work += 2; paid = work;
        ship_psyz_spu_dma_mode();
        ship_psyz_advance_by(3);
        ship_psyz_advance_atomic(2);
        work += 5; paid = work;
        ship_psyz_spu_dma_write(zeroes, chunk);
        ship_psyz_advance_by(3);
        ship_psyz_advance_atomic(2);
        WaitEvent(_spu_EVdma);
        ship_psyz_advance_by(3);
        ship_psyz_advance_atomic(2);
        work += 10; paid = work;
        if (last) break;
        address += sizeof zeroes;
        remaining -= sizeof zeroes;
    }
    work += 2;
    if (saved_mode == 1) {
        reverb_time(&paid, work + 1);
        _spu_transMode = saved_mode;
        work += 2;
    }
    work += 4;
    if (callback) {
        reverb_time(&paid, work + 2);
        _spu_transferCallback = callback;
        work += 4;
    }
    reverb_time(&paid, work + 7);
    ship_psyz_advance_atomic(2);
    return 0;
}
