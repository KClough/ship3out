/* PSY-Z voice frontend. Hardware state belongs to wipe's real mixer;
 * these are the SDK's separate scalar/shadow/allocation metadata owners. */
#include <libspu.h>
#include <psyz.h>
#include "wipe/spu.h"
#include "pal.h"
#include "libspu_private.h"
#include "psyz_memory.h"

static unsigned short voice_read(unsigned int offset)
{
    return spu_read_reg(0x1f801c00u + offset);
}

static void voice_write(unsigned int offset, unsigned short value)
{
    spu_write_reg(0x1f801c00u + offset, value);
}

#undef SPUR
#undef SPUW
#undef SPURV
#undef SPUWV
#undef SPUR_RAW
#undef SPUW_RAW
#define SPUR(field) voice_read(offsetof(SPU_RXX, field))
#define SPUW(field, value) voice_write(offsetof(SPU_RXX, field), (value))
#define SPURV(n, field) voice_read(offsetof(SPU_RXX, voice[n].field))
#define SPUWV(n, field, value) voice_write(offsetof(SPU_RXX, voice[n].field), (value))
#define SPUR_RAW(index) voice_read((index) * 2u)
#define SPUW_RAW(index, value) voice_write((index) * 2u, (value))

s32 _spu_keystat;
s32 _spu_env;
volatile s32 _spu_RQmask;
volatile s32 _spu_RQvoice;
volatile u16 _spu_RQ[10];
s32 _spu_rev_flag;
s32 _spu_rev_reserve_wa;
s32 _spu_rev_offsetaddr;
s32 _spu_mem_mode_plus = 3;
SPU_MALLOC *_spu_memList;
u16 _spu_voice_centerNote[24] = {
    0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000,
    0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000,
    0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000, 0xc000
};

bool ship_psyz_voice_memory(ShipPsyzVisit visit, void *ctx)
{
    /* The allocation records live in game memory. All SDK register accesses
     * and callbacks run on the suspended machine thread. */
#define SAVE(name) do { if (!visit(ctx, (void *)&_spu_##name, sizeof _spu_##name)) return false; } while (0)
    SAVE(keystat); SAVE(env); SAVE(RQmask); SAVE(RQvoice); SAVE(RQ);
    SAVE(voice_centerNote); SAVE(rev_flag); SAVE(rev_reserve_wa); SAVE(rev_offsetaddr);
    SAVE(rev_attr); SAVE(AllocBlockNum); SAVE(AllocLastNum); SAVE(tsa);
    SAVE(transMode); SAVE(trans_mode); SAVE(inTransfer); SAVE(EVdma); SAVE(isCalled);
    SAVE(transferCallback); SAVE(IRQCallback);
#undef SAVE
    return true;
}

/* Retain SDK address rounding and halfword narrowing, without a host pointer
 * disguised as an SPU byte address. This is spu.c's _spu_FsetRXXa contract;
 * this selected frontend supports the console's fixed eight-byte SPU units. */
unsigned _spu_FsetRXXa(unsigned offset, unsigned bytes)
{
    if (bytes & 7u)
        bytes = (bytes + 8u) & ~7u;
    uint16_t units = (uint16_t)(bytes >> 3);
    if (offset == (unsigned)-1)
        return units;
    if (offset != (unsigned)-2)
        SPUW_RAW(offset, units);
    return bytes;
}

/* SCES_028.45 80166870, 80165fa0 and 80165560. Advance at actual bus
 * operations, not after a completed SDK call. These are logical instruction ticks;
 * the platform services intervening sample, field and interrupt deadlines. */
#ifdef SHIP_DS
/* The DS gathers a call's ticks and advances the clock once at its end (and
 * before any atomic step): each advance costs real time there, and the
 * voices only move at field boundaries anyway.  The total is unchanged. */
static uint32_t voice_deferred;
static void voice_time(uint32_t *paid, uint32_t elapsed)
{
    voice_deferred += elapsed - *paid;
    *paid = elapsed;
}
static void voice_flush(void)
{
    const uint32_t ticks = voice_deferred;
    voice_deferred = 0;
    if (ticks) ship_psyz_advance_by(ticks);
}
#else
static void voice_time(uint32_t *paid, uint32_t elapsed)
{
    ship_psyz_advance_by(elapsed - *paid);
    *paid = elapsed;
}
static void voice_flush(void) {}
#endif

static uint16_t voice_volume(bool all, bool use_mode, int16_t mode,
                             int16_t volume, uint32_t *work)
{
    *work += all ? 4u : 7u;
    bool sweep = false;
    if (all || use_mode) {
        *work += 8u;
        if ((uint16_t)(mode - 1u) < 7u) {
            *work += mode == 7 ? 7u : 8u;
            sweep = true;
        }
    }
    *work += 2u;
    uint16_t value = (uint16_t)volume & 0x7fffu;
    if (sweep) {
        *work += volume >= 0x80 ? 7u : volume >= 0 ? 7u : 8u;
        value = (uint16_t)(0x8000u + ((uint16_t)(mode - 1) << 12)) |
                (uint16_t)(volume >= 0x80 ? 0x7f : volume < 0 ? 0 : volume);
    }
    *work += 6u;
    return value;
}


u16 _spu_note2pitch(u16, u16, u16, u16);

void SpuSetVoiceAttr(SpuVoiceAttr *attr)
{
    const uint32_t mask = (uint32_t)attr->mask;
    const bool all = mask == 0;
    uint32_t work = 14, paid = 0;
#define VOICE_GUARD(bit, test) (all ? (work += 2u, true) : (work += (test), (mask & (bit)) != 0))
#define VOICE_STORE(offset, value) do { \
    voice_time(&paid, work - 1u); voice_write((offset), (value)); \
} while (0)
    for (unsigned v = 0; v < 24; ++v) {
        work += 6;
        if (attr->voice & (1ul << v)) {
            const unsigned pos = v * 16;
            if (VOICE_GUARD(0x10u, 5u)) {
                work += 6;
                VOICE_STORE(pos + 4, attr->pitch);
            }
            if (VOICE_GUARD(0x40u, 4u)) {
                work += 3;
                _spu_voice_centerNote[v] = attr->sample_note;
            }
            if (VOICE_GUARD(0x20u, 4u)) {
                const uint16_t center = _spu_voice_centerNote[v], note = attr->note;
                const uint32_t fine = (uint32_t)(note & 0xffu) + (center & 0xffu);
                const int16_t semis = (int16_t)((note >> 8) + ((fine & 0xffffu) >> 7) - (center >> 8));
                const int32_t octave = semis / 12;
                const int16_t remainder = (int16_t)(semis - octave * 12);
                const int16_t shift = (int16_t)(octave - 2 - (remainder < 0));
                work += 54u + (remainder < 0 ? 2u : 0u) + (shift >= 0 ? 2u : 6u);
                VOICE_STORE(pos + 4, _spu_note2pitch(center >> 8, center & 0xffu, note >> 8, note & 0xffu));
            }
            if (VOICE_GUARD(0x01u, 4u)) {
                uint16_t value = voice_volume(all, mask & 0x04u, attr->volmode.left, attr->volume.left, &work);
                VOICE_STORE(pos, value);
            }
            if (VOICE_GUARD(0x02u, 4u)) {
                uint16_t value = voice_volume(all, mask & 0x08u, attr->volmode.right, attr->volume.right, &work);
                VOICE_STORE(pos + 2, value);
            }
            if (VOICE_GUARD(0x80u, 4u)) {
                const uint32_t bytes = (uint32_t)attr->addr;
                work += 34u + (bytes & 7u ? 5u : 0u);
                voice_time(&paid, work - 3u);
                _spu_FsetRXXa(v * 8 + 3, bytes);
            }
            if (VOICE_GUARD(0x10000u, 5u)) {
                const uint32_t bytes = (uint32_t)attr->loop_addr;
                work += 34u + (bytes & 7u ? 5u : 0u);
                voice_time(&paid, work - 3u);
                _spu_FsetRXXa(v * 8 + 7, bytes);
            }
            if (VOICE_GUARD(0x20000u, 6u)) {
                work += 5;
                VOICE_STORE(pos + 8, attr->adsr1);
            }
            if (VOICE_GUARD(0x40000u, 6u)) {
                work += 5;
                VOICE_STORE(pos + 10, attr->adsr2);
            }
            if (VOICE_GUARD(0x800u, 4u)) {
                work += 7u + (attr->ar >= 0x80);
                uint16_t mode = 0;
                if (all || (mask & 0x100u)) {
                    work += (all ? 0u : 3u) + 4u + (attr->a_mode == 5);
                    if (attr->a_mode == 5) mode = 0x80;
                } else work += 3;
                work += 11;
                voice_time(&paid, work - 7u);
                uint16_t adsr = voice_read(pos + 8);
                VOICE_STORE(pos + 8, (adsr & 0xffu) | ((mode | (attr->ar >= 0x80 ? 0x7f : attr->ar)) << 8));
            }
            if (VOICE_GUARD(0x1000u, 4u)) {
                work += 14u + (attr->dr >= 0x10);
                voice_time(&paid, work - 5u);
                uint16_t adsr = voice_read(pos + 8);
                VOICE_STORE(pos + 8, (adsr & 0xff0fu) | ((attr->dr >= 0x10 ? 0xf : attr->dr) << 4));
            }
            if (VOICE_GUARD(0x2000u, 4u)) {
                work += 7u + (attr->sr >= 0x80);
                uint16_t mode = 0x100;
                if (all || (mask & 0x200u)) {
                    const int32_t m = attr->s_mode;
                    work += (all ? 0u : 3u) + 4u;
                    if (m == 5) {work += 2; mode = 0x200;}
                    else if (m < 6) {work += 6; mode = m == 1 ? 0 : 0x100;}
                    else {work += m == 7 ? 6u : 7u; mode = m == 7 ? 0x300 : 0x100;}
                } else work += 3;
                work += 11;
                voice_time(&paid, work - 7u);
                uint16_t adsr = voice_read(pos + 10);
                VOICE_STORE(pos + 10, (adsr & 0x3fu) | ((mode | (attr->sr >= 0x80 ? 0x7f : attr->sr)) << 6));
            }
            if (VOICE_GUARD(0x4000u, 4u)) {
                work += 7u + (attr->rr >= 0x20);
                uint16_t mode = 0;
                if (all || (mask & 0x400u)) {
                    const int32_t m = attr->r_mode;
                    work += (all ? 0u : 3u) + 4u + (m != 3 ? 2u + (m == 7) : 0u);
                    if (m == 7) mode = 0x20;
                } else work += 3;
                work += 9;
                voice_time(&paid, work - 5u);
                uint16_t adsr = voice_read(pos + 10);
                VOICE_STORE(pos + 10, (adsr & 0xffc0u) | mode | (attr->rr >= 0x20 ? 0x1f : attr->rr));
            }
            if (VOICE_GUARD(0x8000u, 4u)) {
                work += 14u + (attr->sl >= 0x10);
                voice_time(&paid, work - 5u);
                uint16_t adsr = voice_read(pos + 8);
                VOICE_STORE(pos + 8, (adsr & 0xfff0u) | (attr->sl >= 0x10 ? 0xf : attr->sl));
            }
        }
        work += 4;
    }
    voice_time(&paid, work + 50u); /* settle loop and return */
    voice_flush();
#undef VOICE_STORE
#undef VOICE_GUARD
}

void SpuSetKey(long on_off, u_long voice_bit)
{
    const uint32_t bits = (uint32_t)voice_bit & 0xffffffu;
    const uint16_t lo = (uint16_t)bits, hi = (uint16_t)(bits >> 16);
    uint32_t paid = 0;
    if (on_off != 0 && on_off != 1) {
        voice_time(&paid, 10);
        voice_flush();
        return;
    }
    if (_spu_env & 1) {
        uint32_t work;
        if (on_off == 1) {
            work = 42u + (_spu_RQ[2] & lo ? 4u : 0u) + (_spu_RQ[3] & hi ? 5u : 0u);
            _spu_RQ[0] = lo; _spu_RQ[1] = hi;
            _spu_RQvoice |= bits;
            _spu_RQ[2] &= (uint16_t)~lo; _spu_RQ[3] &= (uint16_t)~hi;
        } else {
            work = 39u + (_spu_RQ[0] & lo ? 4u : 0u) + (_spu_RQ[1] & hi ? 5u : 0u);
            _spu_RQ[2] = lo; _spu_RQ[3] = hi;
            _spu_RQvoice &= ~bits;
            _spu_RQ[0] &= (uint16_t)~lo; _spu_RQ[1] &= (uint16_t)~hi;
        }
        _spu_RQmask |= 1;
        voice_time(&paid, work);
        voice_flush();
        return;
    }
    if (on_off == 0) {
        /* Taken key-off/env branches and the return each retire with their
         * delay slot before an interrupt may observe the resumed caller. */
        voice_time(&paid, 3);
        voice_flush();
        ship_psyz_advance_atomic(2);
        paid = 5;
        voice_time(&paid, 9);
        voice_flush();
        ship_psyz_advance_atomic(2);
        paid = 11;
        voice_time(&paid, 14);
        voice_write(0x18c, lo);
        voice_time(&paid, 15);
        voice_write(0x18e, hi);
        voice_time(&paid, 17);
        const uint32_t keys = (uint32_t)_spu_keystat & ~bits;
        voice_time(&paid, 21);
        _spu_keystat = (int32_t)keys;
        voice_time(&paid, 22);
        voice_flush();
        ship_psyz_advance_atomic(2);
        return;
    }
    voice_time(&paid, 19);
    voice_write(0x188, lo);
    voice_time(&paid, 21);
    voice_write(0x18a, hi);
    _spu_keystat |= bits;
    voice_time(&paid, 26);
    voice_flush();
}

long SpuGetKeyStatus(u_long voice_bit)
{
    uint32_t paid = 0;
    for (unsigned v = 0; v < 24; ++v) {
        if (!(voice_bit & (1ul << v))) continue;
        voice_time(&paid, 15u + 7u * v);
        const bool keyed = (_spu_keystat & (1u << v)) != 0;
        voice_time(&paid, 20u + 7u * v);
        const uint16_t env = voice_read(v * 16 + 12);
        const long result = keyed ? (env ? 1 : 3) : (env ? 2 : 0);
        voice_time(&paid, 27u + 7u * v + (result == 3));
        voice_flush();
        return result;
    }
    voice_time(&paid, 179);
    voice_flush();
    return -1;
}
