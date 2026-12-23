/* MDEC codec: dequantises run-length data, runs the IDCT and converts colour
 * using the tables the game uploads. The game handles Huffman decoding. */

#include "mdec.h"

#include <stdbool.h>
#include <string.h>

/* Zigzag order: the k'th coefficient in the stream belongs at ZIGZAG[k] of the
 * 8x8 block. */
static const uint8_t ZIGZAG[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63,
};

/* Uploaded by the game with MDEC commands 2 and 3. */
static uint8_t quant_luma[64], quant_chroma[64];
static int16_t scale[64];

/* Decoded pixels, waiting for the DMA out. */
#define MDEC_FIFO (1u << 20)
static uint8_t  fifo[MDEC_FIFO];
static size_t   fifo_len, fifo_read;

/* ---- one block --------------------------------------------------------- */

/* The stream is 16-bit codes.  The first code of a block carries the quant
 * scale and the DC coefficient; the rest are (run, level) pairs, and 0xFE00 --
 * run 63, level 0 -- ends the block. */
typedef struct {
    const uint16_t *code;
    size_t          len, at;
} Bits;

/* (scale / 8, as the reference's per-term division gives it: set with the matrix.) */
static int32_t scale8[64];

/* dst[x + y*8] = (sum over z of src[y + z*8] * scale8[x + z*8] + 0x0FFF) / 0x2000, the zero terms skipped
 * (most coefficients are zero; the sum is the same). */
static void idct_pass(const int32_t *src, int32_t *dst)
{
    for (int y = 0; y < 8; y++) {
        int32_t coef[8];
        const int32_t *row[8];
        int n = 0;
        for (int z = 0; z < 8; z++)
            if (src[y + z * 8]) coef[n] = src[y + z * 8], row[n++] = scale8 + z * 8;
        int32_t *out = dst + y * 8;
        if (!n) {
            for (int x = 0; x < 8; x++) out[x] = 0x0FFF / 0x2000;
            continue;
        }
        int32_t sum[8];
        for (int x = 0; x < 8; x++) sum[x] = coef[0] * row[0][x];
        for (int i = 1; i < n; i++) {
            const int32_t c = coef[i];
            const int32_t *r = row[i];
            for (int x = 0; x < 8; x++) sum[x] += c * r[x];
        }
        for (int x = 0; x < 8; x++) out[x] = (sum[x] + 0x0FFF) / 0x2000;
    }
}

static bool decode_block(Bits *b, const uint8_t *qt, int32_t *out)
{
    int32_t blk[64];
    memset(blk, 0, sizeof blk);

    if (b->at >= b->len) return false;
    uint16_t first = b->code[b->at++];
    int32_t qscale = first >> 10;
    int32_t value = (int32_t)((first & 0x3FFu) ^ 0x200u) - 0x200;
    blk[0] = value * (int32_t)qt[0];

    int k = 0;
    while (b->at < b->len) {
        uint16_t rl = b->code[b->at++];
        if (rl == 0xFE00) break;
        k += (rl >> 10) + 1;
        if (k > 63) break;
        value = (int32_t)((rl & 0x3FFu) ^ 0x200u) - 0x200;
        blk[ZIGZAG[k]] = qscale == 0 ? value * 2
                                     : (value * (int32_t)qt[k] * qscale + 4) >> 3;
    }

    /* Separable IDCT; the scale table is in eighths, the accumulator /0x2000. */
    int32_t tmp[64];
    idct_pass(blk, tmp);
    idct_pass(tmp, blk);
    memcpy(out, blk, sizeof blk);
    return true;
}

/* ---- one macroblock ---------------------------------------------------- */

static uint8_t clamp8(int32_t v) { return v < 0 ? 0 : v > 255 ? 255 : (uint8_t)v; }

/* Cr, Cb at half resolution, then four luma quadrants; output is the 16x16
 * macroblock in raster order. */
static bool decode_macroblock(Bits *b, int depth, bool stp, uint8_t *out)
{
    int32_t cr[64], cb[64], y[4][64];
    if (!decode_block(b, quant_chroma, cr)) return false;
    if (!decode_block(b, quant_chroma, cb)) return false;
    for (int i = 0; i < 4; i++)
        if (!decode_block(b, quant_luma, y[i])) return false;

    /* Each chroma sample's three terms are shared by its 2x2 pixels. */
    const size_t px_bytes = depth == 3 ? 2 : 3, row_bytes = 16 * px_bytes;
    for (int cy = 0; cy < 8; cy++)
        for (int cx = 0; cx < 8; cx++) {
            const int32_t c = cb[cy * 8 + cx], r = cr[cy * 8 + cx];
            const int32_t rt = (91881 * r) >> 16, gt = (22554 * c + 46802 * r) >> 16, bt = (116130 * c) >> 16;
            const int32_t *yb = y[(cy >= 4 ? 2 : 0) + (cx >= 4 ? 1 : 0)];
            for (int dy = 0; dy < 2; dy++) {
                const int py = cy * 2 + dy;
                const int32_t *yr = yb + (py & 7) * 8 + ((cx * 2) & 7);
                uint8_t *o = out + py * row_bytes + cx * 2 * px_bytes;
                for (int dx = 0; dx < 2; dx++) {
                    const int32_t l = yr[dx] + 128;
                    const uint8_t R = clamp8(l + rt), G = clamp8(l - gt), B = clamp8(l + bt);
                    if (depth == 3) {             /* 15-bit, five bits a channel */
                        uint16_t p = (uint16_t)((R >> 3) | ((G >> 3) << 5) | ((B >> 3) << 10));
                        if (stp) p |= 0x8000;
                        o[0] = (uint8_t)(p & 0xFF);
                        o[1] = (uint8_t)(p >> 8);
                        o += 2;
                    } else {
                        o[0] = R, o[1] = G, o[2] = B;
                        o += 3;
                    }
                }
            }
        }
    return true;
}

/* What decode_block reads of a block, without decoding it. */
static bool skip_block(Bits *b)
{
    if (b->at >= b->len) return false;
    b->at++;
    int k = 0;
    while (b->at < b->len) {
        const uint16_t rl = b->code[b->at++];
        if (rl == 0xFE00) break;
        k += (rl >> 10) + 1;
        if (k > 63) break;
    }
    return true;
}

static bool skip_macroblock(Bits *b)
{
    for (int i = 0; i < 6; i++)
        if (!skip_block(b)) return false;
    return true;
}

ShipMdecHelper ship_mdec_helper;
static bool helper_busy;  /* the helper is still decoding FIFO bytes from helper_from on */
static size_t helper_from;

static void helper_done(void)
{
    if (helper_busy) ship_mdec_helper.wait(), helper_busy = false;
}


/* Macroblocks [first, end) of a frame, each into its place in the FIFO. */
typedef struct {
    const uint16_t *code;
    size_t len;
    const uint32_t *starts;
    size_t first, end, bytes;
    int depth;
    bool stp;
} MacroblockJob;

static void macroblocks(void *arg)
{
    const MacroblockJob *j = arg;
    for (size_t i = j->first; i < j->end; i++) {
        Bits b = {j->code, j->len, j->starts[i]};
        decode_macroblock(&b, j->depth, j->stp, fifo + i * j->bytes);
    }
}

/* ---- the calls --------------------------------------------------------- */

static uint32_t out_callback;   /* what the game wants run when a frame lands */

void ship_mdec_in(uint32_t cmd, const uint16_t *param, uint32_t halfwords)
{
    helper_done();
    switch (cmd >> 29) {
    case 2:     /* set quantisation tables; bit 0 says the colour one follows */
        for (int i = 0; i < 32; i++) {
            quant_luma[i * 2 + 0] = (uint8_t)(param[i] & 0xFF);
            quant_luma[i * 2 + 1] = (uint8_t)(param[i] >> 8);
        }
        if (cmd & 1)
            for (int i = 0; i < 32; i++) {
                quant_chroma[i * 2 + 0] = (uint8_t)(param[32 + i] & 0xFF);
                quant_chroma[i * 2 + 1] = (uint8_t)(param[32 + i] >> 8);
            }
        else
            memcpy(quant_chroma, quant_luma, sizeof quant_chroma);
        break;

    case 3:     /* set the inverse-DCT cosine matrix */
        for (int i = 0; i < 64; i++) scale[i] = (int16_t)param[i], scale8[i] = scale[i] / 8;
        break;

    case 1: {   /* decode macroblocks */
        int depth = (int)((cmd >> 27) & 3);
        bool stp  = (cmd >> 25) & 1;
        Bits b = { param, halfwords, 0 };
        fifo_len = fifo_read = 0;
        /* The macroblocks that end in the stream and fit the FIFO, found first so that they can be decoded in
         * two halves at once (each lands at its own place). */
        const size_t bytes = depth == 3 ? 16 * 16 * 2 : 16 * 16 * 3;
        static uint32_t starts[MDEC_FIFO / (16 * 16 * 2) + 1];
        size_t n = 0;
        while (b.at < b.len) {
            const size_t at = b.at;
            if (!skip_macroblock(&b) || (n + 1) * bytes > MDEC_FIFO) break;
            starts[n++] = (uint32_t)at;
        }
        static MacroblockJob all, back;
        all = (MacroblockJob){param, halfwords, starts, 0, n, bytes, depth, stp};
        if (ship_mdec_helper.start && n >= 16) {
            /* The helper decodes the later macroblocks (the later columns) while G decodes the first ones and
             * goes on to take them out; G waits for the helper only to take out the later ones. */
            back = all;
            back.first = all.end = n * 2 / 5;
            ship_mdec_helper.start(macroblocks, &back);
            helper_busy = true, helper_from = back.first * bytes;
            macroblocks(&all);
        } else {
            macroblocks(&all);
        }
        fifo_len = n * bytes;
        break;
    }

    default:
        break;
    }
}

void ship_mdec_out(uint32_t *dst, uint32_t words)
{
    const size_t want = (size_t)words * 4;
    if (helper_busy && fifo_read + want > helper_from) helper_done();
    const size_t have = fifo_read < fifo_len ? fifo_len - fifo_read : 0;
    const size_t n = have < want ? have : want;
    /* (little-endian: the FIFO's bytes are the words' bytes in order) */
    memcpy(dst, fifo + fifo_read, n);
    memset((uint8_t *)dst + n, 0, want - n);
    fifo_read += want;
}

void ship_mdec_out_callback(uint32_t fn) { out_callback = fn; }
uint32_t ship_mdec_out_callback_get(void) { return out_callback; }

uint32_t ship_mdec_buf_size(const uint16_t *bs) { return bs[0]; }
