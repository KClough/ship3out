/* M-only retail libspu allocation frontend: 801655f0, 80165680,
 * 80166160, 80166430, 80166620 and 8016be20. Recovered from ag3-decomp
 * revision 8cbb764f69a57a520f19d758fb93ccba88a0ca74; src/modern/UPSTREAM_NOTICE.
 * Host pointers address caller-owned, naturally aligned native records.
 * Record addresses/sizes are fixed-width SPU RAM offsets, never pointers.
 * Each body retires its own SCES_028.45 instruction path. Only taken branches
 * and calls/returns are indivisible with their delay slots; the list holds no
 * device state, so stores need no tick of their own. */
#include <stdint.h>
#include "pal.h"
#include <libspu.h>
#include "libspu_private.h"

#define LIST_TAIL 0x40000000u
#define LIST_FREE 0x80000000u
#define LIST_DEAD 0x2fffffffu
#define LIST_ADDR 0x0fffffffu

int _spu_AllocBlockNum;
int _spu_AllocLastNum;
s32 _spu_mem_mode_unitM = 7;
u16 _spu_tsa;

/* Retire a conditional branch pair and return its decision. */
static bool branch(bool taken)
{
    (taken ? ship_psyz_advance_atomic : ship_psyz_advance_by)(2);
    return taken;
}

/* SDK compaction: merge, mark empty, sort, drop one tombstone, fold the free
 * tail. Merge scans may read past the last record exactly as retail does. */
void _spu_gcSPU(void)
{
    SPU_MALLOC *list = _spu_memList;
    int last = _spu_AllocLastNum;
    ship_psyz_advance_by(3);
    if (branch(last < 0)) {
        branch(true); /* 8016befc re-tests the same negative count */
    } else {
        ship_psyz_advance_by(9);
        int i = 0;
        do {
            bool merged = false;
            ship_psyz_advance_by(3);
            if (!branch(!(list[i].addr & LIST_FREE))) {
                int j = i + 1;
                ship_psyz_advance_by(4);
                while (!branch(list[j].addr != LIST_DEAD)) {
                    ship_psyz_advance_atomic(2);
                    ship_psyz_advance_by(2);
                    ++j;
                }
                ship_psyz_advance_by(5);
                const uint32_t next = list[j].addr;
                if (!branch(!(next & LIST_FREE))) {
                    ship_psyz_advance_by(4);
                    if (!branch((next & LIST_ADDR) != (list[i].addr & LIST_ADDR) + list[i].size)) {
                        list[j].addr = LIST_DEAD;
                        list[i].size += list[j].size;
                        ship_psyz_advance_by(5);
                        ship_psyz_advance_atomic(2);
                        merged = true;
                    }
                }
            }
            if (!merged) {
                ship_psyz_advance_by(2);
                ++i;
            }
            ship_psyz_advance_by(1);
        } while (branch(i <= last));
        ship_psyz_advance_by(3);
        branch(false);
        ship_psyz_advance_by(6);
        i = 0;
        do {
            ship_psyz_advance_by(2);
            if (!branch(list[i].size != 0)) {
                list[i].addr = LIST_DEAD;
                ship_psyz_advance_by(1);
            }
            ship_psyz_advance_by(2);
            ++i;
        } while (branch(i <= last));
    }

    ship_psyz_advance_by(3);
    if (!branch(last < 0)) {
        ship_psyz_advance_by(6);
        int i = 0;
        do {
            ship_psyz_advance_by(3);
            if (branch(list[i].addr & LIST_TAIL))
                break;
            ship_psyz_advance_by(2);
            if (!branch(last < i + 1)) {
                ship_psyz_advance_by(4);
                int j = i + 1;
                do {
                    ship_psyz_advance_by(3);
                    if (branch(list[j].addr & LIST_TAIL))
                        break;
                    ship_psyz_advance_by(4);
                    if (!branch(!((list[j].addr & LIST_ADDR) < (list[i].addr & LIST_ADDR)))) {
                        const SPU_MALLOC swap = list[i];
                        list[i] = list[j];
                        list[j] = swap;
                        ship_psyz_advance_by(6);
                    }
                    ship_psyz_advance_by(2);
                    ++j;
                } while (branch(j <= last));
            }
            ship_psyz_advance_by(4);
            ++i;
        } while (branch(i <= last));
    }

    ship_psyz_advance_by(3);
    if (!branch(last < 0)) {
        ship_psyz_advance_by(6);
        int i = 0;
        do {
            ship_psyz_advance_by(3);
            if (branch(list[i].addr & LIST_TAIL))
                break;
            if (!branch(list[i].addr != LIST_DEAD)) {
                list[i] = list[last];
                _spu_AllocLastNum = i;
                ship_psyz_advance_by(7);
                ship_psyz_advance_atomic(2);
                break;
            }
            ship_psyz_advance_by(4);
            ++i;
        } while (branch(i <= last));
    }

    ship_psyz_advance_by(4);
    int i = _spu_AllocLastNum - 1;
    if (!branch(i < 0)) {
        ship_psyz_advance_by(8);
        do {
            ship_psyz_advance_by(3);
            if (branch(!(list[i].addr & LIST_FREE)))
                break;
            list[i].addr = (list[i].addr & LIST_ADDR) | LIST_TAIL;
            list[i].size += list[_spu_AllocLastNum].size;
            _spu_AllocLastNum = i;
            ship_psyz_advance_by(13);
            --i;
        } while (branch(i >= 0));
    }
    ship_psyz_advance_atomic(2);
}

long SpuInitMalloc(long num, char *top)
{
    uint32_t count = (uint32_t)num;
    ship_psyz_advance_by(1);
    if (!branch(count != 0 && !(count & 0x80000000u))) {
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_atomic(2);
        return 0;
    }
    _spu_memList = (SPU_MALLOC *)top;
    _spu_memList[0].addr = 0x40001010u;
    _spu_memList[0].size = (0x10000u << _spu_mem_mode_plus) - 0x1010u;
    _spu_AllocLastNum = 0;
    _spu_AllocBlockNum = (int)count;
    ship_psyz_advance_by(14);
    ship_psyz_advance_atomic(2);
    return count;
}

long SpuMalloc(long size)
{
    int selected = -1;
    uint32_t reserved = 0;
    uint32_t length = (uint32_t)size;
    uint32_t unit_mask = (uint32_t)_spu_mem_mode_unitM;
    ship_psyz_advance_by(10);
    if (branch(_spu_rev_reserve_wa != 0)) {
        reserved = (0x10000u - (uint32_t)_spu_rev_offsetaddr) << _spu_mem_mode_plus;
        ship_psyz_advance_by(7);
    } else {
        ship_psyz_advance_atomic(2);
    }
    /* Preserve the retail test (~mask, not mask), including tiny/zero and
     * wrapped requests. Shift-right/left clears low bits even after wrap;
     * unsigned arithmetic avoids signed overflow/negative-left-shift UB. */
    ship_psyz_advance_by(5);
    if (!branch(!(length & ~unit_mask))) {
        length += unit_mask;
        ship_psyz_advance_by(1);
    }
    length = (length >> _spu_mem_mode_plus) << _spu_mem_mode_plus;
    ship_psyz_advance_by(9);
    if (!branch(!(_spu_memList[0].addr & LIST_TAIL))) {
        ship_psyz_advance_atomic(2);
        selected = 0;
    } else {
        ship_psyz_advance_atomic(2);
        _spu_gcSPU();
        const int count = _spu_AllocBlockNum;
        ship_psyz_advance_by(4);
        if (!branch(!(0 < count))) {
            ship_psyz_advance_by(7);
            int i = 0;
            do {
                const SPU_MALLOC *block = &_spu_memList[i];
                ship_psyz_advance_by(3);
                if (branch(block->addr & LIST_TAIL)) {
                    ship_psyz_advance_atomic(2);
                    selected = i;
                    break;
                }
                if (!branch(!(block->addr & LIST_FREE))) {
                    ship_psyz_advance_by(3);
                    if (!branch(block->size < length)) {
                        ship_psyz_advance_atomic(2);
                        selected = i;
                        break;
                    }
                }
                ship_psyz_advance_by(2);
                ++i;
            } while (branch(i < count));
        }
    }
    long result = -1;
    ship_psyz_advance_by(1);
    if (!branch(selected == -1)) {
        SPU_MALLOC *block = &_spu_memList[selected];
        ship_psyz_advance_by(7);
        if (!branch(!(block->addr & LIST_TAIL))) {
            ship_psyz_advance_by(4);
            if (!branch(!(selected < _spu_AllocBlockNum))) {
                ship_psyz_advance_by(4);
                if (!branch(block->size - reserved < length)) {
                    const int next = selected + 1;
                    _spu_memList[next].addr = ((block->addr & LIST_ADDR) + length) | LIST_TAIL;
                    _spu_memList[next].size = block->size - length;
                    _spu_AllocLastNum = next;
                    block->size = length;
                    block->addr &= LIST_ADDR;
                    ship_psyz_advance_by(19);
                    ship_psyz_advance_atomic(2);
                    _spu_gcSPU();
                    result = _spu_memList[selected].addr;
                    ship_psyz_advance_by(5);
                    ship_psyz_advance_atomic(2);
                }
            }
        } else {
            ship_psyz_advance_by(3);
            if (!branch(!(length < block->size))) {
                ship_psyz_advance_by(6);
                if (!branch(!(_spu_AllocLastNum < _spu_AllocBlockNum))) {
                    const SPU_MALLOC tail = _spu_memList[_spu_AllocLastNum];
                    _spu_memList[_spu_AllocLastNum].addr = (block->addr + length) | LIST_FREE;
                    _spu_memList[_spu_AllocLastNum].size = block->size - length;
                    _spu_memList[++_spu_AllocLastNum] = tail;
                    ship_psyz_advance_by(15);
                }
            }
            block->size = length;
            block->addr &= LIST_ADDR;
            ship_psyz_advance_by(8);
            ship_psyz_advance_atomic(2);
            _spu_gcSPU();
            result = _spu_memList[selected].addr;
            ship_psyz_advance_by(5);
        }
    }
    ship_psyz_advance_by(5);
    ship_psyz_advance_atomic(2);
    return result;
}

void SpuFree(unsigned long addr)
{
    const uint32_t address = (uint32_t)addr;
    const int count = _spu_AllocBlockNum;
    ship_psyz_advance_by(4);
    if (!branch(count <= 0)) {
        ship_psyz_advance_by(7);
        int i = 0;
        do {
            const uint32_t flags = _spu_memList[i].addr;
            ship_psyz_advance_by(3);
            if (branch(flags & LIST_TAIL))
                break;
            if (!branch(flags != address)) {
                _spu_memList[i].addr = address | LIST_FREE;
                ship_psyz_advance_atomic(2);
                break;
            }
            ship_psyz_advance_by(1);
            ++i;
        } while (branch(i < count));
    }
    ship_psyz_advance_atomic(2);
    _spu_gcSPU();
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
}

int _SpuIsInAllocateArea_(unsigned address)
{
    ship_psyz_advance_by(1);
    unsigned shift = _spu_mem_mode_plus;
    ship_psyz_advance_by(2);
    const SPU_MALLOC *block = _spu_memList;
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    address <<= shift;
    if (!block) {
        ship_psyz_advance_atomic(2);
        ship_psyz_advance_atomic(2);
        return 0;
    }
    ship_psyz_advance_by(5);
    for (;; ++block) {
        uint32_t flags = block->addr;
        ship_psyz_advance_by(3);
        if (flags & 0x80000000u) {
            ship_psyz_advance_atomic(2);
            ship_psyz_advance_atomic(2);
            continue;
        }
        ship_psyz_advance_by(2);
        if (flags & 0x40000000u) {
            ship_psyz_advance_atomic(2);
            ship_psyz_advance_by(1);
            ship_psyz_advance_atomic(2);
            return 0;
        }
        ship_psyz_advance_by(3);
        if ((flags & 0x0fffffffu) >= address) {
            ship_psyz_advance_atomic(2);
            ship_psyz_advance_atomic(2);
            return 1;
        }
        ship_psyz_advance_by(2);
        uint32_t end = (flags & 0x0fffffffu) + block->size;
        ship_psyz_advance_by(4);
        if (address < end) {
            ship_psyz_advance_atomic(2);
            ship_psyz_advance_atomic(2);
            return 1;
        }
        ship_psyz_advance_by(2);
        ship_psyz_advance_atomic(2);
    }
}

long SpuReserveReverbWorkArea(long on_off)
{
    ship_psyz_advance_by(1);
    bool available = false;
    if ((uint32_t)on_off != 0) {
        ship_psyz_advance_by(4);
        unsigned address = (uint32_t)_spu_rev_offsetaddr;
        ship_psyz_advance_atomic(2);
        available = !_SpuIsInAllocateArea_(address);
        branch(!available);
    } else {
        ship_psyz_advance_atomic(2);
    }
    ship_psyz_advance_by(1);
    if (available) {
        ship_psyz_atomic_begin();
        ship_psyz_advance_by(1);
        _spu_rev_reserve_wa = 1;
        ship_psyz_advance_by(1);
        ship_psyz_atomic_end();
    } else {
        _spu_rev_reserve_wa = 0;
        ship_psyz_advance_by(2);
    }
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    return available;
}

/* Same SDK address-selection contract as s_stsa.c, with explicit 32-bit
 * argument arithmetic. Selection alone does not transfer bytes. */
unsigned long SpuSetTransferStartAddr(unsigned long addr)
{
    uint32_t address = (uint32_t)addr;
    ship_psyz_advance_by(6);
    if (branch(address - 0x1010u > 0x7efe8u)) {
        ship_psyz_advance_by(3);
        ship_psyz_advance_atomic(2);
        return 0;
    }
    ship_psyz_advance_atomic(2);
    /* 8016b5ac _spu_FsetRXXa(-1): fixed unit 8 (mode 2), divisor nonzero,
     * round only a misaligned address, then the -2/-1 selector tests. */
    ship_psyz_advance_by(3);
    branch(false);
    ship_psyz_advance_by(4);
    branch(true);
    ship_psyz_advance_by(1);
    if (!branch(!(address & 7u)))
        ship_psyz_advance_by(5);
    ship_psyz_advance_by(5);
    branch(false);
    ship_psyz_advance_by(1);
    branch(false);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_atomic(2);
    _spu_tsa = (u16)_spu_FsetRXXa((unsigned)-1, address);
    ship_psyz_advance_by(6);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    return (uint32_t)_spu_tsa << _spu_mem_mode_plus;
}
