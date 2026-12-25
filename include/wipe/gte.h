#ifndef WIPE_GTE_H
#define WIPE_GTE_H

#include <stdint.h>

#ifdef SHIP_PSX
#include <gte_hw.h>
#else
/* The PlayStation's GTE (COP2): saturation, overflow flags, the reciprocal-table
 * division and the MVMVA far-colour bug are all reproduced. */

typedef struct {
    /* Data registers, held in the shapes the operations use.  The raw-word
     * view MFC2 sees is rebuilt on read. */
    int16_t  v[3][3];       /* VXY0/VZ0 .. VXY2/VZ2 */
    uint8_t  rgbc[4];       /* R, G, B, CODE */
    uint16_t otz;
    int16_t  ir[4];         /* IR0..IR3 */
    int16_t  sxy[3][2];     /* screen XY FIFO */
    uint16_t sz[4];         /* screen Z FIFO */
    uint8_t  rgb[3][4];     /* colour FIFO */
    uint32_t res1;
    int32_t  mac[4];        /* MAC0..MAC3 */
    int32_t  lzcs;
    int32_t  lzcr;

    /* Control registers. */
    int16_t  rt[3][3];      /* rotation matrix */
    int32_t  tr[3];         /* translation */
    int16_t  llm[3][3];     /* light matrix */
    int32_t  bk[3];         /* background colour */
    int16_t  lcm[3][3];     /* colour matrix */
    int32_t  fc[3];         /* far colour */
    int32_t  ofx, ofy;
    uint16_t h;             /* projection plane distance */
    int16_t  dqa;
    int32_t  dqb;
    int16_t  zsf3, zsf4;
    uint32_t flag;

    /* Native undefined CODE provenance: RGBC, then RGB0..2; zero means defined.
     * Kept with the owner so copies and FIFO shifts retain the read guard. */
    uint32_t code_origin[4];
} Gte;

void     gte_reset(Gte *g);

/* LZCS write and LZCR read, including the all-sign-bits cases. */
static inline unsigned gte_leading_sign(Gte *g, int32_t value)
{
    const uint32_t other = value < 0 ? ~(uint32_t)value : (uint32_t)value;
    g->lzcs = value;
    g->lzcr = other ? __builtin_clz(other) : 32;
    return g->lzcr;
}

/* Load IR1..3, SQR with the requested shift (0 or 12), then sum MAC1..3
 * modulo 2^32. Retains the instruction's IR, MAC and FLAG side effects. */
int32_t gte_square_sum(Gte *, int16_t x, int16_t y, int16_t z, unsigned shift);

/* Full-word game reads abort if CODE has no native source. */
uint32_t gte_read_data(const Gte *g, unsigned index);
/* SXY2 that RTPS (sf=1, lm=0) would give for vec, without changing the GTE. */
uint32_t gte_rtps_sxy(const Gte *g, const int16_t vec[3]);
/* Inspection only: does not consume CODE or waive the game-read guard. */
uint32_t gte_peek_data(const Gte *g, unsigned index);
/* Only RGBC/RGB0..2, explicitly excluding the CODE byte. */
uint32_t gte_read_rgb(const Gte *g, unsigned index);
void     gte_write_rgbc_undefined(Gte *g, uint32_t rgb, uint32_t origin);
void     gte_write_data(Gte *g, unsigned index, uint32_t value);
uint32_t gte_read_ctrl(const Gte *g, unsigned index);
void     gte_write_ctrl(Gte *g, unsigned index, uint32_t value);

/* Run one COP2 command word (the full instruction, including the opcode). */
void     gte_execute(Gte *g, uint32_t word);

/* Inline register access.  The race logic moves about 870 data registers a
 * frame through these; most are plain fields, so they are stored or loaded in
 * place, exactly as the out-of-line functions would.  RGBC/RGB0..2 (the
 * undefined-CODE guard), the SXY FIFO push, IRGB and ORGB stay out of line. */
#if !defined(WIPE_GTE_IMPL) && !defined(GTE_NO_INLINE_REGS)
static inline __attribute__((always_inline))
void gte_write_data_inline(Gte *g, unsigned index, uint32_t value)
{
    unsigned i = index & 0x1F;
    if (i - 8u < 4u)       { g->ir[i - 8] = (int16_t)value; return; }
    if (i - 24u < 4u)      { g->mac[i - 24] = (int32_t)value; return; }
    if (__builtin_constant_p(i)) {
        if (i <= 5 && !(i & 1)) { g->v[i / 2][0] = (int16_t)value; g->v[i / 2][1] = (int16_t)(value >> 16); return; }
        if (i <= 5)              { g->v[i / 2][2] = (int16_t)value; return; }
        if (i == 7)              { g->otz = (uint16_t)value; return; }
        if (i - 16u < 4u)        { g->sz[i - 16] = (uint16_t)value; return; }
        if (i == 30) {
            uint32_t other = value >> 31 ? ~value : value;
            g->lzcs = (int32_t)value;
            g->lzcr = other ? __builtin_clz(other) : 32;
            return;
        }
    }
    gte_write_data(g, index, value);
}

static inline __attribute__((always_inline))
uint32_t gte_read_data_inline(const Gte *g, unsigned index)
{
    unsigned i = index & 0x1F;
    if (i - 8u < 4u)       return (uint32_t)(int32_t)g->ir[i - 8];
    if (i - 24u < 4u)      return (uint32_t)g->mac[i - 24];
    if (__builtin_constant_p(i)) {
        if (i <= 5 && !(i & 1)) return ((uint32_t)g->v[i / 2][0] & 0xFFFFu) | ((uint32_t)(uint16_t)g->v[i / 2][1] << 16);
        if (i <= 5)              return (uint32_t)(int32_t)g->v[i / 2][2];
        if (i == 7)              return g->otz;
        if (i - 12u < 4u) {
            unsigned k = i == 15 ? 2 : i - 12;   /* SXYP mirrors SXY2 */
            return ((uint32_t)g->sxy[k][0] & 0xFFFFu) | ((uint32_t)(uint16_t)g->sxy[k][1] << 16);
        }
        if (i - 16u < 4u)        return g->sz[i - 16];
        if (i == 23)             return g->res1;
        if (i == 30)             return (uint32_t)g->lzcs;
        if (i == 31)             return (uint32_t)g->lzcr;
    }
    return gte_read_data(g, index);
}
#define gte_write_data(g, i, v) gte_write_data_inline((g), (i), (v))
#define gte_read_data(g, i) gte_read_data_inline((g), (i))
#endif

#endif /* SHIP_PSX */

#endif /* WIPE_GTE_H */
