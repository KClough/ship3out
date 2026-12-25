/* The GTE (COP2).  Relies on arithmetic right shift of negatives (asserted
 * below); MAC1..3 accumulate across 44 bits, so accumulation is int64_t. */

#define WIPE_GTE_IMPL
#include "wipe/gte.h"
#if defined(SHIP_DS3D) && !defined(SHIP_HOT)
/* Nintendo DS: the per-face paths run from ITCM, the ARM9's zero-wait code
 * memory; from main RAM their instruction-cache misses dominated. */
#define SHIP_HOT_STR2(x) #x
#define SHIP_HOT_STR(x) SHIP_HOT_STR2(x)
#define SHIP_HOT __attribute__((section(".itcm.text." SHIP_HOT_STR(__LINE__) "." SHIP_HOT_STR(__COUNTER__))))
#elif !defined(SHIP_HOT)
#define SHIP_HOT
#endif

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(((int64_t)-1 >> 1) == -1, "needs arithmetic right shift");

#define MAC0_MAX  ((int64_t)INT32_MAX)
#define MAC0_MIN  ((int64_t)INT32_MIN)
#define MAC123_MAX (((int64_t)1 << 43) - 1)
#define MAC123_MIN (-((int64_t)1 << 43))

static inline int32_t s32_of(uint32_t v) { return (int32_t)v; }
static inline int16_t s16_of(uint32_t v) { return (int16_t)(uint16_t)v; }
static inline int64_t sar(int64_t v, int n) { return v >> n; }

/* The reciprocal table the division step uses, 257 entries.  The GTE does not
 * divide: it looks one up here and refines it twice, and for some inputs the
 * answer differs from a true quotient.  That difference is the point. */
/* Classic may be the only GTE user in the host process. The table must not
 * depend on a machine calling gte_reset, or be rewritten while Classic reads it. */
#define UNR(i) ((0x40000 / (0x100 + (i)) + 1) / 2 - 0x101)
#define UNR4(i) UNR(i), UNR((i)+1), UNR((i)+2), UNR((i)+3)
#define UNR16(i) UNR4(i), UNR4((i)+4), UNR4((i)+8), UNR4((i)+12)
static const uint8_t unr_table[257] = {
    UNR16(0x00), UNR16(0x10), UNR16(0x20), UNR16(0x30),
    UNR16(0x40), UNR16(0x50), UNR16(0x60), UNR16(0x70),
    UNR16(0x80), UNR16(0x90), UNR16(0xa0), UNR16(0xb0),
    UNR16(0xc0), UNR16(0xd0), UNR16(0xe0), UNR16(0xf0),
    0 /* UNR(256) saturates at zero */
};
#undef UNR16
#undef UNR4
#undef UNR

void gte_reset(Gte *g)
{
    memset(g, 0, sizeof(*g));
    g->lzcr = 32;               /* LZCS of 0 leaves 32 */
}

/* ---- register file ----------------------------------------------------- */

static uint32_t pack(int32_t lo, int32_t hi)
{
    return ((uint32_t)lo & 0xFFFFu) | (((uint32_t)hi & 0xFFFFu) << 16);
}

static uint32_t read_irgb(const Gte *g)
{
    uint32_t out = 0;
    for (int n = 1; n <= 3; n++) {
        int32_t field = g->ir[n] >> 7;
        if (field < 0) field = 0;
        if (field > 0x1F) field = 0x1F;
        out |= (uint32_t)field << ((n - 1) * 5);
    }
    return out;
}

uint32_t gte_peek_data(const Gte *g, unsigned index)
{
    unsigned i = index & 0x1F;
    switch (i) {
    case 0: case 2: case 4:
        return pack(g->v[i / 2][0], g->v[i / 2][1]);
    case 1: case 3: case 5:
        return (uint32_t)(int32_t)g->v[i / 2][2];       /* sign-extended */
    case 6:
        return (uint32_t)g->rgbc[0] | ((uint32_t)g->rgbc[1] << 8)
             | ((uint32_t)g->rgbc[2] << 16) | ((uint32_t)g->rgbc[3] << 24);
    case 7:
        return g->otz;
    case 8: case 9: case 10: case 11:
        return (uint32_t)(int32_t)g->ir[i - 8];
    case 12: case 13: case 14:
        return pack(g->sxy[i - 12][0], g->sxy[i - 12][1]);
    case 15:
        /* SXYP mirrors the newest entry; only writing moves the FIFO. */
        return pack(g->sxy[2][0], g->sxy[2][1]);
    case 16: case 17: case 18: case 19:
        return g->sz[i - 16];
    case 20: case 21: case 22: {
        const uint8_t *c = g->rgb[i - 20];
        return (uint32_t)c[0] | ((uint32_t)c[1] << 8)
             | ((uint32_t)c[2] << 16) | ((uint32_t)c[3] << 24);
    }
    case 23:
        return g->res1;
    case 24: case 25: case 26: case 27:
        return (uint32_t)g->mac[i - 24];
    case 28: case 29:
        return read_irgb(g);
    case 30:
        return (uint32_t)g->lzcs;
    default:
        return (uint32_t)g->lzcr;
    }
}

/* Out of line, so the register read the game makes constantly stays small. */
__attribute__((cold, noinline, noreturn))
static void undefined_code_read(unsigned i, uint32_t origin, void *caller)
{
    fprintf(stderr, "undefined GTE CODE read: register %u, producer %08x, caller %p\n", i, origin, caller);
    abort();
}

#ifdef GTE_HIST
extern unsigned gte_n_read, gte_n_write;
#endif
SHIP_HOT uint32_t gte_read_data(const Gte *g, unsigned index)
{
#ifdef GTE_HIST
    ++gte_n_read;
#endif
    unsigned i = index & 31;
    uint32_t origin = i == 6 ? g->code_origin[0] :
        i >= 20 && i <= 22 ? g->code_origin[i - 19] : 0;
    if (origin) undefined_code_read(i, origin, __builtin_return_address(0));
    return gte_peek_data(g, i);
}

uint32_t gte_read_rgb(const Gte *g, unsigned index)
{
    unsigned i = index & 31;
    if (i != 6 && (i < 20 || i > 22)) abort();
    return gte_peek_data(g, i) & 0x00ffffffu;
}

void gte_write_rgbc_undefined(Gte *g, uint32_t rgb, uint32_t origin)
{
    if (!origin) abort();
    /* Zero is storage, not a defined CODE: full-word consumers must fail. */
    gte_write_data(g, 6, rgb & 0x00ffffffu);
    g->code_origin[0] = origin;
}

SHIP_HOT void gte_write_data(Gte *g, unsigned index, uint32_t value)
{
#ifdef GTE_HIST
    ++gte_n_write;
#endif
    unsigned i = index & 0x1F;
    switch (i) {
    case 0: case 2: case 4:
        g->v[i / 2][0] = s16_of(value);
        g->v[i / 2][1] = s16_of(value >> 16);
        break;
    case 1: case 3: case 5:
        g->v[i / 2][2] = s16_of(value);
        break;
    case 6:
        g->code_origin[0] = 0;
        for (int n = 0; n < 4; n++)
            g->rgbc[n] = (uint8_t)(value >> (n * 8));
        break;
    case 7:  g->otz = (uint16_t)value; break;
    case 8: case 9: case 10: case 11:
        g->ir[i - 8] = s16_of(value);
        break;
    case 12: case 13: case 14:
        g->sxy[i - 12][0] = s16_of(value);
        g->sxy[i - 12][1] = s16_of(value >> 16);
        break;
    case 15:
        /* Writing SXYP pushes the FIFO; this is how a program seeds it. */
        memmove(g->sxy[0], g->sxy[1], 2 * sizeof(g->sxy[0]));
        g->sxy[2][0] = s16_of(value);
        g->sxy[2][1] = s16_of(value >> 16);
        break;
    case 16: case 17: case 18: case 19:
        g->sz[i - 16] = (uint16_t)value;
        break;
    case 20: case 21: case 22:
        g->code_origin[i - 19] = 0;
        for (int n = 0; n < 4; n++)
            g->rgb[i - 20][n] = (uint8_t)(value >> (n * 8));
        break;
    case 23: g->res1 = value; break;
    case 24: case 25: case 26: case 27:
        g->mac[i - 24] = s32_of(value);
        break;
    case 28:
        /* IRGB expands three 5-bit fields into IR1..IR3. */
        g->ir[1] = (int16_t)((value & 0x1F) * 0x80);
        g->ir[2] = (int16_t)(((value >> 5) & 0x1F) * 0x80);
        g->ir[3] = (int16_t)(((value >> 10) & 0x1F) * 0x80);
        break;
    case 29: break;                                  /* ORGB is read-only */
    case 30:
        gte_leading_sign(g, s32_of(value));
        break;
    default: break;                                  /* LZCR is read-only */
    }
}

/* Matrix control registers pack two elements per word; the fifth holds one. */
static uint32_t read_matrix(const int16_t m[3][3], unsigned slot)
{
    const int16_t flat[9] = { m[0][0], m[0][1], m[0][2],
                              m[1][0], m[1][1], m[1][2],
                              m[2][0], m[2][1], m[2][2] };
    if (slot == 4)
        return (uint32_t)(int32_t)flat[8];           /* sign-extended */
    return pack(flat[slot * 2], flat[slot * 2 + 1]);
}

static void write_matrix(int16_t m[3][3], unsigned slot, uint32_t value)
{
    static const uint8_t cell[9][2] = {
        {0,0},{0,1},{0,2},{1,0},{1,1},{1,2},{2,0},{2,1},{2,2}
    };
    if (slot == 4) {
        m[2][2] = s16_of(value);
        return;
    }
    m[cell[slot * 2][0]][cell[slot * 2][1]] = s16_of(value);
    m[cell[slot * 2 + 1][0]][cell[slot * 2 + 1][1]] = s16_of(value >> 16);
}

static void refresh_error_bit(Gte *g)
{
    /* Bit 31 is the OR of the bits the hardware calls errors: the MAC
     * overflows (30..23) and the SZ/divide/MAC0 group (18..13). */
    if (g->flag & 0x7F87E000u)
        g->flag |= 0x80000000u;
    else
        g->flag &= 0x7FFFFFFFu;
}

uint32_t gte_read_ctrl(const Gte *g, unsigned index)
{
    unsigned i = index & 0x1F;
    if (i <= 4)   return read_matrix(g->rt, i);
    if (i <= 7)   return (uint32_t)g->tr[i - 5];
    if (i <= 12)  return read_matrix(g->llm, i - 8);
    if (i <= 15)  return (uint32_t)g->bk[i - 13];
    if (i <= 20)  return read_matrix(g->lcm, i - 16);
    if (i <= 23)  return (uint32_t)g->fc[i - 21];
    switch (i) {
    case 24: return (uint32_t)g->ofx;
    case 25: return (uint32_t)g->ofy;
    /* H is used as unsigned but reads back sign-extended.  Hardware quirk,
     * not a transcription slip. */
    case 26: return (uint32_t)(int32_t)(int16_t)g->h;
    case 27: return (uint32_t)(int32_t)g->dqa;
    case 28: return (uint32_t)g->dqb;
    case 29: return (uint32_t)(int32_t)g->zsf3;
    case 30: return (uint32_t)(int32_t)g->zsf4;
    default: return g->flag;
    }
}

void gte_write_ctrl(Gte *g, unsigned index, uint32_t value)
{
    unsigned i = index & 0x1F;
    if (i <= 4)        { write_matrix(g->rt,  i,      value); return; }
    if (i <= 7)        { g->tr[i - 5]  = s32_of(value);       return; }
    if (i <= 12)       { write_matrix(g->llm, i - 8,  value); return; }
    if (i <= 15)       { g->bk[i - 13] = s32_of(value);       return; }
    if (i <= 20)       { write_matrix(g->lcm, i - 16, value); return; }
    if (i <= 23)       { g->fc[i - 21] = s32_of(value);       return; }
    switch (i) {
    case 24: g->ofx  = s32_of(value); break;
    case 25: g->ofy  = s32_of(value); break;
    case 26: g->h    = (uint16_t)value; break;
    case 27: g->dqa  = s16_of(value); break;
    case 28: g->dqb  = s32_of(value); break;
    case 29: g->zsf3 = s16_of(value); break;
    case 30: g->zsf4 = s16_of(value); break;
    default:
        /* Bit 31 is not writable: it is recomputed from the others. */
        g->flag = value & 0x7FFFF000u;
        refresh_error_bit(g);
        break;
    }
}

/* ---- flags and saturation ----------------------------------------------
 *
 * Every saturation truncates its argument to 32 bits first, and that is not a
 * formality.  The accumulators are wider than the registers, so a sum can be
 * large and positive while the 32 bits that survive are negative.  Saturating
 * the wide value would clamp such a result to +7FFF where the hardware clamps
 * it to -8000 -- a sign error, not a rounding one.  The overflow flags are
 * still judged on the wide value, which is why they are separate steps.
 */

static void set_flag(Gte *g, int bit) { g->flag |= 1u << bit; }

/* Flag a MAC0 overflow and return the value *untruncated*: SX2, SY2, IR0 and
 * OTZ are all derived before MAC0 narrows to its register. */
static int64_t check_mac0(Gte *g, int64_t value)
{
    if (value > MAC0_MAX)      set_flag(g, 16);
    else if (value < MAC0_MIN) set_flag(g, 15);
    return value;
}

/* Overflow for MAC1..3 is judged on the full 44-bit accumulator. */
static int64_t check_mac(Gte *g, int n, int64_t value)
{
    if (value > MAC123_MAX)      set_flag(g, 30 - (n - 1));
    else if (value < MAC123_MIN) set_flag(g, 27 - (n - 1));
    return value;
}

static void store_mac(Gte *g, int n, int64_t value)
{
    g->mac[n] = (int32_t)value;
}

static int16_t saturate_ir(Gte *g, int n, int64_t wide, int lm)
{
    int32_t value = (int32_t)wide;
    int32_t low = lm ? 0 : -0x8000;
    if (value > 0x7FFF) { set_flag(g, 24 - (n - 1)); return 0x7FFF; }
    if (value < low)    { set_flag(g, 24 - (n - 1)); return (int16_t)low; }
    return (int16_t)value;
}

static int16_t saturate_ir0(Gte *g, int64_t wide)
{
    int32_t value = (int32_t)wide;
    if (value > 0x1000) { set_flag(g, 12); return 0x1000; }
    if (value < 0)      { set_flag(g, 12); return 0; }
    return (int16_t)value;
}

static uint16_t saturate_sz3(Gte *g, int64_t wide)
{
    int32_t value = (int32_t)wide;
    if (value > 0xFFFF) { set_flag(g, 18); return 0xFFFF; }
    if (value < 0)      { set_flag(g, 18); return 0; }
    return (uint16_t)value;
}

static int16_t saturate_sxy(Gte *g, int64_t wide, int bit)
{
    int32_t value = (int32_t)wide;
    if (value > 0x3FF)  { set_flag(g, bit); return 0x3FF; }
    if (value < -0x400) { set_flag(g, bit); return -0x400; }
    return (int16_t)value;
}

static uint8_t saturate_colour(Gte *g, int32_t value, int bit)
{
    if (value > 0xFF) { set_flag(g, bit); return 0xFF; }
    if (value < 0)    { set_flag(g, bit); return 0; }
    return (uint8_t)value;
}

/* ---- shared building blocks -------------------------------------------- */

static void mac_to_ir(Gte *g, int lm)
{
    for (int n = 1; n <= 3; n++)
        g->ir[n] = saturate_ir(g, n, g->mac[n], lm);
}

/* Push MAC1..3 / 16 into the colour FIFO, keeping the current CODE. */
static void push_colour(Gte *g)
{
    uint8_t r = saturate_colour(g, (int32_t)sar(g->mac[1], 4), 21);
    uint8_t gg = saturate_colour(g, (int32_t)sar(g->mac[2], 4), 20);
    uint8_t b = saturate_colour(g, (int32_t)sar(g->mac[3], 4), 19);
    for (int k = 0; k < 4; ++k) { g->rgb[0][k] = g->rgb[1][k]; g->rgb[1][k] = g->rgb[2][k]; }
    g->rgb[2][0] = r; g->rgb[2][1] = gg; g->rgb[2][2] = b;
    g->rgb[2][3] = g->rgbc[3];
    g->code_origin[1] = g->code_origin[2];
    g->code_origin[2] = g->code_origin[3];
    g->code_origin[3] = g->code_origin[0];
}

static void push_sz(Gte *g, uint16_t value)
{
    g->sz[0] = g->sz[1]; g->sz[1] = g->sz[2]; g->sz[2] = g->sz[3];
    g->sz[3] = value;
}

static void push_sxy(Gte *g, int16_t x, int16_t y)
{
    g->sxy[0][0] = g->sxy[1][0]; g->sxy[0][1] = g->sxy[1][1];
    g->sxy[1][0] = g->sxy[2][0]; g->sxy[1][1] = g->sxy[2][1];
    g->sxy[2][0] = x; g->sxy[2][1] = y;
}

/* (T << 12) + M * V, shifted, into MAC1..3 and IR1..3.  The accumulation is
 * checked after every add, which is what the hardware does: a sum that
 * overflows and comes back still sets the flag. */
static void matrix_multiply(Gte *g, const int16_t m[3][3], const int16_t vec[3],
                            const int32_t t[3], int sf, int lm)
{
    for (int row = 0; row < 3; row++) {
        int64_t acc = check_mac(g, row + 1, (int64_t)t[row] << 12);
        for (int col = 0; col < 3; col++)
            acc = check_mac(g, row + 1, acc + (int64_t)m[row][col] * vec[col]);
        store_mac(g, row + 1, sar(acc, sf));
    }
    mac_to_ir(g, lm);
}

/* The depth-cueing step shared by DPCS, DPCT, INTPL, NCDS, CDP and DCPL.
 * MAC1..3 holds the colour being cued; the far colour is approached in
 * proportion to IR0.  The intermediate saturation is always done as if lm were
 * zero -- the difference of two colours is signed -- while the final one
 * honours lm. */
static void interpolate(Gte *g, int sf, int lm)
{
    int32_t base[4] = { 0, g->mac[1], g->mac[2], g->mac[3] };
    for (int n = 1; n <= 3; n++) {
        int64_t value = check_mac(g, n, ((int64_t)g->fc[n - 1] << 12) - base[n]);
        g->ir[n] = saturate_ir(g, n, sar(value, sf), 0);
    }
    for (int n = 1; n <= 3; n++) {
        int64_t acc = check_mac(g, n, (int64_t)g->ir[n] * g->ir[0] + base[n]);
        store_mac(g, n, sar(acc, sf));
    }
    mac_to_ir(g, lm);
}

/* [R,G,B] * [IR1,IR2,IR3] << 4, the modulation the NCC/NCD operations do. */
static void colour_times_ir(Gte *g)
{
    for (int n = 1; n <= 3; n++)
        store_mac(g, n, check_mac(g, n,
                  ((int64_t)g->rgbc[n - 1] * g->ir[n]) << 4));
}

/* H*20000h/SZ3, rounded, saturated at 1FFFFh: a table reciprocal plus two
 * Newton-Raphson refinements.  Where it disagrees with a true quotient, the
 * hardware's answer is this one. */
static int64_t divide(Gte *g)
{
    if (g->h >= (uint32_t)g->sz[3] * 2) {
        /* Beyond twice the projection distance nothing is representable; this
         * is the only path that sets the flag. */
        set_flag(g, 17);
        return 0x1FFFF;
    }
    /* SZ3 is not zero here, since H >= 2 * 0 takes the branch above.
     * Normalise it to bit 15. */
    const int shift = __builtin_clz((uint32_t)g->sz[3]) - 16;
    const uint32_t divisor = (uint32_t)g->sz[3] << shift;
    uint64_t numerator = (uint64_t)g->h << shift;
    uint32_t u = unr_table[(divisor - 0x7FC0) >> 7] + 0x101;
    uint32_t step = (0x2000080u - divisor * u) >> 8;
    step = (0x0000080u + step * u) >> 8;
    uint64_t result = ((numerator * step) + 0x8000) >> 16;
    /* The clamp cannot bind given the check above, but the hardware applies it
     * unconditionally and without a flag. */
    return result > 0x1FFFF ? 0x1FFFF : (int64_t)result;
}

/* ---- operations -------------------------------------------------------- */

SHIP_HOT static void op_rtps(Gte *g, int index, int sf, int lm, int depth)
{
    const int16_t *vec = g->v[index];
    int64_t full = 0;
    /* With |TR| below 2^30 no partial sum can leave the 44-bit range, so the
     * per-step overflow checks would never fire and are skipped. */
    const bool small = ((uint32_t)g->tr[0] + 0x40000000u) < 0x80000000u &&
                       ((uint32_t)g->tr[1] + 0x40000000u) < 0x80000000u &&
                       ((uint32_t)g->tr[2] + 0x40000000u) < 0x80000000u;
    for (int row = 0; row < 3; row++) {
        int64_t acc;
        if (small)
            acc = (int64_t)g->tr[row] * 4096 + (int32_t)(g->rt[row][0] * vec[0]) +
                  (int32_t)(g->rt[row][1] * vec[1]) + (int32_t)(g->rt[row][2] * vec[2]);
        else {
            acc = check_mac(g, row + 1, (int64_t)g->tr[row] * 4096);
            for (int col = 0; col < 3; col++)
                acc = check_mac(g, row + 1, acc + (int64_t)g->rt[row][col] * vec[col]);
        }
        store_mac(g, row + 1, sar(acc, sf));
        if (row == 2) full = acc;
    }
    /* IR1 and IR2 saturate normally.  IR3's flag is judged as if sf had been
     * 12 even when it was not, so a run with sf=0 sets the flag for a value
     * the register itself can hold. */
    g->ir[1] = saturate_ir(g, 1, g->mac[1], lm);
    g->ir[2] = saturate_ir(g, 2, g->mac[2], lm);
    int64_t quirk = sar(full, 12);
    if (quirk < -0x8000 || quirk > 0x7FFF)
        set_flag(g, 22);
    int32_t ir3 = g->mac[3];
    int32_t low = lm ? 0 : -0x8000;
    if (ir3 < low)      ir3 = low;
    if (ir3 > 0x7FFF)   ir3 = 0x7FFF;
    g->ir[3] = (int16_t)ir3;

    push_sz(g, saturate_sz3(g, sar(full, 12)));

    int64_t quotient = divide(g);
    /* Each projection step runs through MAC0 in turn, so MAC0 is left holding
     * whichever step ran last. */
    int64_t x = check_mac0(g, quotient * g->ir[1] + g->ofx);
    g->mac[0] = (int32_t)x;
    int64_t y = check_mac0(g, quotient * g->ir[2] + g->ofy);
    g->mac[0] = (int32_t)y;
    push_sxy(g, saturate_sxy(g, sar(x, 16), 14),
                saturate_sxy(g, sar(y, 16), 13));
    if (depth) {
        int64_t value = check_mac0(g, quotient * g->dqa + g->dqb);
        g->mac[0] = (int32_t)value;
        g->ir[0] = saturate_ir0(g, sar(value, 12));
    }
}

/* RTPS without the flag bookkeeping, for the common case where no step
 * saturates or overflows: then every flag is clear and the registers match
 * op_rtps exactly. Returns false, having changed nothing, otherwise. */
SHIP_HOT static bool rtps_fast(Gte *g, int index, int sf, int lm, int depth)
{
    const int16_t *vec = g->v[index];
    const int32_t t0 = g->tr[0], t1 = g->tr[1], t2 = g->tr[2];
    /* |TR| < 2^30 keeps every partial sum inside the 44-bit accumulator. */
    if (((uint32_t)t0 + 0x40000000u) >= 0x80000000u || ((uint32_t)t1 + 0x40000000u) >= 0x80000000u ||
        ((uint32_t)t2 + 0x40000000u) >= 0x80000000u) return false;
    const int32_t v0 = vec[0], v1 = vec[1], v2 = vec[2];
    const int64_t a1 = (int64_t)t0 * 4096 + (int64_t)(g->rt[0][0] * v0) + (int64_t)(g->rt[0][1] * v1) + (int64_t)(g->rt[0][2] * v2);
    const int64_t a2 = (int64_t)t1 * 4096 + (int64_t)(g->rt[1][0] * v0) + (int64_t)(g->rt[1][1] * v1) + (int64_t)(g->rt[1][2] * v2);
    const int64_t a3 = (int64_t)t2 * 4096 + (int64_t)(g->rt[2][0] * v0) + (int64_t)(g->rt[2][1] * v1) + (int64_t)(g->rt[2][2] * v2);
    const int32_t m1 = (int32_t)sar(a1, sf), m2 = (int32_t)sar(a2, sf), m3 = (int32_t)sar(a3, sf);
    const int32_t low = lm ? 0 : -0x8000;
    if (m1 > 0x7FFF || m1 < low || m2 > 0x7FFF || m2 < low) return false;
    const int64_t z = sar(a3, 12);
    if (z < 0 || z > 0x7FFF) return false;          /* flags 22 and 18 */
    const uint32_t sz = (uint32_t)z;
    if (g->h >= sz * 2) return false;               /* flag 17 */
    const int shift = __builtin_clz(sz) - 16;
    const uint32_t divisor = sz << shift;
    const uint64_t numerator = (uint64_t)g->h << shift;
    const uint32_t u = unr_table[(divisor - 0x7FC0) >> 7] + 0x101;
    uint32_t step = (0x2000080u - divisor * u) >> 8;
    step = (0x0000080u + step * u) >> 8;
    uint64_t q = ((numerator * step) + 0x8000) >> 16;
    if (q > 0x1FFFF) q = 0x1FFFF;
    const int64_t quotient = (int64_t)q;
    const int64_t x = quotient * m1 + g->ofx, y = quotient * m2 + g->ofy;
    if (x > MAC0_MAX || x < MAC0_MIN || y > MAC0_MAX || y < MAC0_MIN) return false;
    const int32_t sx = (int32_t)sar(x, 16), sy = (int32_t)sar(y, 16);
    if (sx > 0x3FF || sx < -0x400 || sy > 0x3FF || sy < -0x400) return false;
    int64_t dq = 0;
    if (depth) {
        dq = quotient * g->dqa + g->dqb;
        if (dq > MAC0_MAX || dq < MAC0_MIN) return false;
        const int32_t ir0 = (int32_t)sar(dq, 12);
        if (ir0 > 0x1000 || ir0 < 0) return false;
        g->ir[0] = (int16_t)ir0;
    }
    g->mac[1] = m1; g->mac[2] = m2; g->mac[3] = m3;
    g->ir[1] = (int16_t)m1; g->ir[2] = (int16_t)m2;
    g->ir[3] = (int16_t)(m3 < low ? low : m3 > 0x7FFF ? 0x7FFF : m3);
    push_sz(g, (uint16_t)sz);
    push_sxy(g, (int16_t)sx, (int16_t)sy);
    g->mac[0] = (int32_t)(depth ? dq : y);
    return true;
}

/* SXY2 as RTPS with sf=1 and lm=0 would leave it for this vertex, without
 * changing the GTE: the same arithmetic as op_rtps, saturations included,
 * for code that wants only the screen position of many vertices. */
SHIP_HOT uint32_t gte_rtps_sxy(const Gte *g, const int16_t vec[3])
{
    const bool small = ((uint32_t)g->tr[0] + 0x40000000u) < 0x80000000u &&
                       ((uint32_t)g->tr[1] + 0x40000000u) < 0x80000000u &&
                       ((uint32_t)g->tr[2] + 0x40000000u) < 0x80000000u;
    int64_t acc[3];
    for (int row = 0; row < 3; row++) {
        if (small)
            acc[row] = (int64_t)g->tr[row] * 4096 + (int32_t)(g->rt[row][0] * vec[0]) +
                       (int32_t)(g->rt[row][1] * vec[1]) + (int32_t)(g->rt[row][2] * vec[2]);
        else {
            int64_t a = (int64_t)g->tr[row] * 4096;
            for (int col = 0; col < 3; col++) a += (int64_t)g->rt[row][col] * vec[col];
            acc[row] = a;
        }
    }
    int32_t ir1 = (int32_t)sar(acc[0], 12), ir2 = (int32_t)sar(acc[1], 12);
    if (ir1 > 0x7FFF) ir1 = 0x7FFF; else if (ir1 < -0x8000) ir1 = -0x8000;
    if (ir2 > 0x7FFF) ir2 = 0x7FFF; else if (ir2 < -0x8000) ir2 = -0x8000;
    int32_t z = (int32_t)sar(acc[2], 12);
    if (z > 0xFFFF) z = 0xFFFF; else if (z < 0) z = 0;
    int64_t quotient;
    if (g->h >= (uint32_t)z * 2) quotient = 0x1FFFF;
    else {
        const int shift = __builtin_clz((uint32_t)z) - 16;
        const uint32_t divisor = (uint32_t)z << shift;
        const uint64_t numerator = (uint64_t)g->h << shift;
        const uint32_t u = unr_table[(divisor - 0x7FC0) >> 7] + 0x101;
        uint32_t step = (0x2000080u - divisor * u) >> 8;
        step = (0x0000080u + step * u) >> 8;
        const uint64_t q = ((numerator * step) + 0x8000) >> 16;
        quotient = q > 0x1FFFF ? 0x1FFFF : (int64_t)q;
    }
    int32_t sx = (int32_t)sar(quotient * ir1 + g->ofx, 16), sy = (int32_t)sar(quotient * ir2 + g->ofy, 16);
    if (sx > 0x3FF) sx = 0x3FF; else if (sx < -0x400) sx = -0x400;
    if (sy > 0x3FF) sy = 0x3FF; else if (sy < -0x400) sy = -0x400;
    return (uint32_t)(uint16_t)sx | (uint32_t)(uint16_t)sy << 16;
}

static void op_nclip(Gte *g)
{
    int64_t x0 = g->sxy[0][0], y0 = g->sxy[0][1];
    int64_t x1 = g->sxy[1][0], y1 = g->sxy[1][1];
    int64_t x2 = g->sxy[2][0], y2 = g->sxy[2][1];
    g->mac[0] = (int32_t)check_mac0(g, x0 * y1 + x1 * y2 + x2 * y0
                                     - x0 * y2 - x1 * y0 - x2 * y1);
}

static void op_op(Gte *g, int sf, int lm)
{
    int64_t d1 = g->rt[0][0], d2 = g->rt[1][1], d3 = g->rt[2][2];
    int64_t i1 = g->ir[1], i2 = g->ir[2], i3 = g->ir[3];
    store_mac(g, 1, sar(check_mac(g, 1, i3 * d2 - i2 * d3), sf));
    store_mac(g, 2, sar(check_mac(g, 2, i1 * d3 - i3 * d1), sf));
    store_mac(g, 3, sar(check_mac(g, 3, i2 * d1 - i1 * d2), sf));
    mac_to_ir(g, lm);
}

static void op_dpcs(Gte *g, int sf, int lm, int from_fifo)
{
    /* DPCT walks the FIFO from its oldest entry and pushes under itself; DPCS
     * takes the colour register instead. */
    const uint8_t *source = from_fifo ? g->rgb[0] : g->rgbc;
    for (int n = 1; n <= 3; n++)
        store_mac(g, n, check_mac(g, n, (int64_t)source[n - 1] << 16));
    interpolate(g, sf, lm);
    push_colour(g);
}

static void op_intpl(Gte *g, int sf, int lm)
{
    for (int n = 1; n <= 3; n++)
        store_mac(g, n, check_mac(g, n, (int64_t)g->ir[n] << 12));
    interpolate(g, sf, lm);
    push_colour(g);
}

static void op_mvmva(Gte *g, uint32_t word, int sf, int lm)
{
    unsigned mx = (word >> 17) & 3, sv = (word >> 15) & 3, cv = (word >> 13) & 3;
    int16_t garbage[3][3];
    const int16_t (*m)[3];
    int16_t vec[3];
    const int32_t zero[3] = { 0, 0, 0 };
    const int32_t *t;

    if (mx == 0)      m = g->rt;
    else if (mx == 1) m = g->llm;
    else if (mx == 2) m = g->lcm;
    else {
        /* There is no fourth matrix.  The hardware reads a mix of the colour
         * register and IR0 instead, and this is what it reads. */
        int16_t r = (int16_t)(g->rgbc[0] << 4);
        garbage[0][0] = (int16_t)-r; garbage[0][1] = r; garbage[0][2] = g->ir[0];
        garbage[1][0] = garbage[1][1] = garbage[1][2] = g->rt[0][2];
        garbage[2][0] = garbage[2][1] = garbage[2][2] = g->rt[1][1];
        m = garbage;
    }

    if (sv == 3) { vec[0] = g->ir[1]; vec[1] = g->ir[2]; vec[2] = g->ir[3]; }
    else         { for (int n = 0; n < 3; n++) vec[n] = g->v[sv][n]; }

    if (cv == 0)      t = g->tr;
    else if (cv == 1) t = g->bk;
    else if (cv == 2) t = g->fc;
    else              t = zero;

    if (cv == 2) {
        /* The far-colour translation is bugged: the first product is added to
         * FC, saturated into IR to set the flags, then thrown away.  Only the
         * second and third products survive into MAC. */
        for (int row = 0; row < 3; row++) {
            int64_t acc = check_mac(g, row + 1, (int64_t)t[row] << 12);
            acc = check_mac(g, row + 1, acc + (int64_t)m[row][0] * vec[0]);
            saturate_ir(g, row + 1, sar(acc, sf), 0);
            acc = check_mac(g, row + 1, (int64_t)m[row][1] * vec[1]);
            acc = check_mac(g, row + 1, acc + (int64_t)m[row][2] * vec[2]);
            store_mac(g, row + 1, sar(acc, sf));
        }
        mac_to_ir(g, lm);
    } else {
        matrix_multiply(g, m, vec, t, sf, lm);
    }
}

/* The two matrix steps every lighting operation starts with. */
static void light(Gte *g, int index, int sf, int lm)
{
    const int32_t zero[3] = { 0, 0, 0 };
    int16_t ir[3];
    matrix_multiply(g, g->llm, g->v[index], zero, sf, lm);
    ir[0] = g->ir[1]; ir[1] = g->ir[2]; ir[2] = g->ir[3];
    matrix_multiply(g, g->lcm, ir, g->bk, sf, lm);
}

static void op_ncs(Gte *g, int index, int sf, int lm, int count)
{
    for (int step = 0; step < count; step++) {
        light(g, index + step, sf, lm);
        push_colour(g);
        mac_to_ir(g, lm);
    }
}

static void op_nccs(Gte *g, int index, int sf, int lm, int count)
{
    for (int step = 0; step < count; step++) {
        light(g, index + step, sf, lm);
        colour_times_ir(g);
        for (int n = 1; n <= 3; n++)
            store_mac(g, n, sar(g->mac[n], sf));
        mac_to_ir(g, lm);
        push_colour(g);
    }
}

static void op_ncds(Gte *g, int index, int sf, int lm, int count)
{
    for (int step = 0; step < count; step++) {
        light(g, index + step, sf, lm);
        colour_times_ir(g);
        interpolate(g, sf, lm);
        push_colour(g);
    }
}

static void op_cc(Gte *g, int sf, int lm)
{
    int16_t ir[3] = { g->ir[1], g->ir[2], g->ir[3] };
    matrix_multiply(g, g->lcm, ir, g->bk, sf, lm);
    colour_times_ir(g);
    for (int n = 1; n <= 3; n++)
        store_mac(g, n, sar(g->mac[n], sf));
    mac_to_ir(g, lm);
    push_colour(g);
}

static void op_cdp(Gte *g, int sf, int lm)
{
    int16_t ir[3] = { g->ir[1], g->ir[2], g->ir[3] };
    matrix_multiply(g, g->lcm, ir, g->bk, sf, lm);
    colour_times_ir(g);
    interpolate(g, sf, lm);
    push_colour(g);
}

static void op_dcpl(Gte *g, int sf, int lm)
{
    colour_times_ir(g);
    interpolate(g, sf, lm);
    push_colour(g);
}

static void op_sqr(Gte *g, int sf, int lm)
{
    /* Signed halfwords square into 31 bits. Neither 44-bit MAC overflow
     * nor a negative IR is possible, including for -32768. */
    for (int n = 1; n <= 3; n++) {
        int32_t value = g->ir[n];
        g->mac[n] = (value * value) >> sf;
        g->ir[n] = saturate_ir(g, n, g->mac[n], lm);
    }
}

int32_t gte_square_sum(Gte *g, int16_t x, int16_t y, int16_t z, unsigned shift)
{
    g->ir[1] = x;
    g->ir[2] = y;
    g->ir[3] = z;
    g->flag = 0;
    op_sqr(g, shift, 1);
    refresh_error_bit(g);
    return (int32_t)((uint32_t)g->mac[1] + (uint32_t)g->mac[2] + (uint32_t)g->mac[3]);
}

static void op_avsz(Gte *g, int count)
{
    int64_t total, value;
    if (count == 3) {
        total = (int64_t)g->sz[1] + g->sz[2] + g->sz[3];
        value = check_mac0(g, (int64_t)g->zsf3 * total);
    } else {
        total = (int64_t)g->sz[0] + g->sz[1] + g->sz[2] + g->sz[3];
        value = check_mac0(g, (int64_t)g->zsf4 * total);
    }
    g->mac[0] = (int32_t)value;
    g->otz = saturate_sz3(g, sar(value, 12));
}

static void op_gpf(Gte *g, int sf, int lm)
{
    for (int n = 1; n <= 3; n++)
        store_mac(g, n, sar(check_mac(g, n, (int64_t)g->ir[n] * g->ir[0]), sf));
    mac_to_ir(g, lm);
    push_colour(g);
}

static void op_gpl(Gte *g, int sf, int lm)
{
    int32_t base[4] = { 0, g->mac[1], g->mac[2], g->mac[3] };
    for (int n = 1; n <= 3; n++) {
        int64_t acc = check_mac(g, n, (int64_t)g->ir[n] * g->ir[0]
                                    + ((int64_t)base[n] << sf));
        store_mac(g, n, sar(acc, sf));
    }
    mac_to_ir(g, lm);
    push_colour(g);
}

__attribute__((noinline)) static void gte_execute_cold(Gte *g, uint32_t word)
{
    int sf = ((word >> 19) & 1) ? 12 : 0;
    int lm = (word >> 10) & 1;

    switch (word & 0x3F) {
#ifndef GTE_NO_FAST
    case 0x01: if (!rtps_fast(g, 0, sf, lm, 1)) op_rtps(g, 0, sf, lm, 1); break;
#else
    case 0x01: op_rtps(g, 0, sf, lm, 1); break;
#endif
    case 0x06: op_nclip(g); break;
    case 0x0C: op_op(g, sf, lm); break;
    case 0x10: op_dpcs(g, sf, lm, 0); break;
    case 0x11: op_intpl(g, sf, lm); break;
    case 0x12: op_mvmva(g, word, sf, lm); break;
    case 0x13: op_ncds(g, 0, sf, lm, 1); break;
    case 0x14: op_cdp(g, sf, lm); break;
    case 0x16: op_ncds(g, 0, sf, lm, 3); break;
    case 0x1B: op_nccs(g, 0, sf, lm, 1); break;
    case 0x1C: op_cc(g, sf, lm); break;
    case 0x1E: op_ncs(g, 0, sf, lm, 1); break;
    case 0x20: op_ncs(g, 0, sf, lm, 3); break;
    case 0x28: op_sqr(g, sf, lm); break;
    case 0x29: op_dcpl(g, sf, lm); break;
    case 0x2A: for (int i = 0; i < 3; i++) op_dpcs(g, sf, lm, 1); break;
    case 0x2D: op_avsz(g, 3); break;
    case 0x2E: op_avsz(g, 4); break;
    case 0x30:
        for (int i = 0; i < 3; i++)
#ifndef GTE_NO_FAST
            if (!rtps_fast(g, i, sf, lm, i == 2))
#endif
                op_rtps(g, i, sf, lm, i == 2);
        break;
    case 0x3D: op_gpf(g, sf, lm); break;
    case 0x3E: op_gpl(g, sf, lm); break;
    case 0x3F: op_nccs(g, 0, sf, lm, 3); break;
    default: break;             /* undefined commands still clear FLAG */
    }
}

/* The commands the race issues every frame stay in fast memory; the rest
 * are dispatched from main RAM, which keeps the hot paths of the renderer in
 * ITCM as well. */
#ifdef GTE_HIST
unsigned gte_hist[64], gte_mvmva_hist[256], gte_hist_t[64], gte_n_read, gte_n_write;
extern uint32_t ds3d_now(void);
static void gte_execute_inner(Gte *g, uint32_t word);
SHIP_HOT void gte_execute(Gte *g, uint32_t word)
{
    uint32_t t0 = ds3d_now();
    gte_execute_inner(g, word);
    gte_hist_t[word & 0x3F] += ds3d_now() - t0;
}
#define gte_execute gte_execute_inner
static
#endif
SHIP_HOT void gte_execute(Gte *g, uint32_t word)
{
    g->flag = 0;
#ifdef GTE_HIST
    ++gte_hist[word & 0x3F];
    if ((word & 0x3F) == 0x12) ++gte_mvmva_hist[((word >> 13) & 0x3F) | ((word >> 19) & 1) << 6 | ((word >> 10) & 1) << 7];
#endif
    int sf = ((word >> 19) & 1) ? 12 : 0;
    int lm = (word >> 10) & 1;

    switch (word & 0x3F) {
#ifndef GTE_NO_FAST
    case 0x01: if (!rtps_fast(g, 0, sf, lm, 1)) op_rtps(g, 0, sf, lm, 1); break;
#else
    case 0x01: op_rtps(g, 0, sf, lm, 1); break;
#endif
    case 0x06: op_nclip(g); break;
    case 0x28: {
        /* SQR, the race logic's most frequent command (about 100 a frame).
         * IR squared is at most 2^30, so MAC1..3 cannot overflow and the
         * result is never negative: only the IR upper bound can flag. */
        for (int n = 1; n <= 3; n++) {
            const int32_t mac = (int32_t)g->ir[n] * g->ir[n] >> sf;
            g->mac[n] = mac;
            if (mac > 0x7FFF) { g->flag |= 1u << (25 - n); g->ir[n] = 0x7FFF; }
            else g->ir[n] = (int16_t)mac;
        }
        break;
    }
    case 0x2D: op_avsz(g, 3); break;
    case 0x2E: op_avsz(g, 4); break;
    case 0x30:
        for (int i = 0; i < 3; i++)
#ifndef GTE_NO_FAST
            if (!rtps_fast(g, i, sf, lm, i == 2))
#endif
                op_rtps(g, i, sf, lm, i == 2);
        break;
    default: gte_execute_cold(g, word); break;
    }
    refresh_error_bit(g);
}
