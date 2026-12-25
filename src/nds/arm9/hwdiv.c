/* Nintendo DS: 64-bit division on the ARM9's hardware divider.
 *
 * The emulated PS1 clock divides 64-bit tick counts by constants many times
 * a frame, and the compiler's software routine takes hundreds of cycles each
 * time. The divider does a 64 by 64 bit signed division in about 34 cycles,
 * so __aeabi_uldivmod and __aeabi_ldivmod are wrapped (see hwdiv.s): values
 * the signed divider can hold go to it, with interrupts held off so nothing
 * else uses it meanwhile, and the rest to a plain shift-and-subtract loop. */
#include <nds.h>
#include <stdint.h>
/* ARM code, not Thumb: the 32 by 32 to 64 bit multiplies here are single
 * instructions in ARM mode and library calls in Thumb. */
#pragma GCC target ("arm")

static void soft_udivmod(uint64_t n, uint64_t d, uint64_t out[2])
{
    if (!d) { out[0] = UINT64_MAX; out[1] = n; return; }
    uint64_t q = 0, r = 0;
    for (int bit = 63; bit >= 0; --bit) {
        r = r << 1 | ((n >> bit) & 1);
        if (r >= d) { r -= d; q |= (uint64_t)1 << bit; }
    }
    out[0] = q; out[1] = r;
}

ITCM_CODE static void hw_divmod(int64_t n, int64_t d, int64_t out[2])
{
    const uint32_t ime = REG_IME;
    REG_IME = 0;
    if ((REG_DIVCNT & DIV_MODE_MASK) != DIV_64_64) REG_DIVCNT = DIV_64_64;
    REG_DIV_NUMER = n;
    REG_DIV_DENOM = d;
    while (REG_DIVCNT & DIV_BUSY) {}
    out[0] = REG_DIV_RESULT;
    out[1] = REG_DIVREM_RESULT;
    REG_IME = ime;
}

ITCM_CODE void ds_uldivmod(uint64_t n, uint64_t d, uint64_t out[2])
{
    if (!d || (n >> 63) || (d >> 63)) { soft_udivmod(n, d, out); return; }
    hw_divmod((int64_t)n, (int64_t)d, (int64_t *)out);
}

ITCM_CODE void ds_ldivmod(int64_t n, int64_t d, int64_t out[2])
{
    if (!d || n == INT64_MIN || d == INT64_MIN) {
        /* C semantics, by way of magnitudes. */
        const int neg_q = (n < 0) != (d < 0), neg_r = n < 0;
        uint64_t u[2];
        soft_udivmod(n < 0 ? (uint64_t)0 - (uint64_t)n : (uint64_t)n,
                     d < 0 ? (uint64_t)0 - (uint64_t)d : (uint64_t)d, u);
        out[0] = (int64_t)(neg_q ? (uint64_t)0 - u[0] : u[0]);
        out[1] = (int64_t)(neg_r ? (uint64_t)0 - u[1] : u[1]);
        return;
    }
    hw_divmod(n, d, out);
}

/* 32-bit division, from the game's own code: __aeabi_idiv, __aeabi_idivmod,
 * __aeabi_uidiv and __aeabi_uidivmod are wrapped too. The divider's 32 by 32
 * bit signed mode gives C's truncated quotient and remainder; division by
 * zero, INT_MIN / -1 and unsigned values past 2^31 go to the library's own
 * routine, so every result is the one the game got before. */
int __real___aeabi_idiv(int n, int d);
uint64_t __real___aeabi_idivmod(int n, int d);
unsigned __real___aeabi_uidiv(unsigned n, unsigned d);
uint64_t __real___aeabi_uidivmod(unsigned n, unsigned d);

ITCM_CODE static inline void div32_start(int32_t n, int32_t d)
{
    if ((REG_DIVCNT & DIV_MODE_MASK) != DIV_32_32) REG_DIVCNT = DIV_32_32;
    REG_DIV_NUMER_L = n;
    REG_DIV_DENOM_L = d;
    while (REG_DIVCNT & DIV_BUSY) {}
}

ITCM_CODE int __wrap___aeabi_idiv(int n, int d)
{
    if (!d || (n == INT32_MIN && d == -1)) return __real___aeabi_idiv(n, d);
#ifdef DIV32_CHECKED
    /* No interrupt hold: an interrupt that used the divider meanwhile shows
     * as a quotient and remainder that do not give back n. */
    div32_start(n, d);
    const int q = REG_DIV_RESULT_L, r = REG_DIVREM_RESULT_L;
    if ((int)((unsigned)q * (unsigned)d + (unsigned)r) != n || (r && ((r ^ n) < 0)) ||
        (unsigned)(r < 0 ? -r : r) >= (unsigned)(d < 0 ? -d : d))
        return __real___aeabi_idiv(n, d);
    return q;
#else
    const uint32_t ime = REG_IME;
    REG_IME = 0;
    div32_start(n, d);
    const int q = REG_DIV_RESULT_L;
    REG_IME = ime;
    return q;
#endif
}

ITCM_CODE uint64_t __wrap___aeabi_idivmod(int n, int d)
{
    if (!d || (n == INT32_MIN && d == -1)) return __real___aeabi_idivmod(n, d);
    const uint32_t ime = REG_IME;
    REG_IME = 0;
    div32_start(n, d);
    const uint32_t q = (uint32_t)REG_DIV_RESULT_L, r = (uint32_t)REG_DIVREM_RESULT_L;
    REG_IME = ime;
    return q | (uint64_t)r << 32;
}

ITCM_CODE unsigned __wrap___aeabi_uidiv(unsigned n, unsigned d)
{
    if (!d || ((n | d) >> 31)) return __real___aeabi_uidiv(n, d);
    const uint32_t ime = REG_IME;
    REG_IME = 0;
    div32_start((int32_t)n, (int32_t)d);
    const unsigned q = (unsigned)REG_DIV_RESULT_L;
    REG_IME = ime;
    return q;
}

ITCM_CODE uint64_t __wrap___aeabi_uidivmod(unsigned n, unsigned d)
{
    if (!d || ((n | d) >> 31)) return __real___aeabi_uidivmod(n, d);
    const uint32_t ime = REG_IME;
    REG_IME = 0;
    div32_start((int32_t)n, (int32_t)d);
    const uint32_t q = (uint32_t)REG_DIV_RESULT_L, r = (uint32_t)REG_DIVREM_RESULT_L;
    REG_IME = ime;
    return q | (uint64_t)r << 32;
}
