#ifndef SHIP_GAME_GTE_NATIVE_H
#define SHIP_GAME_GTE_NATIVE_H
#include <libgte.h>
#include "wipe/gte.h"

/* Game commands retain their full retail instruction word. Register reads and
 * writes use gte_{read,write}_{data,ctrl}; they include all sign extension,
 * FIFO, read-only-register, packed-color and FLAG transfer semantics. Matching
 * asm's register-allocation/fence spellings do not become duplicate APIs. */
enum {
    SHIP_GTE_INTPL = 0x4a980011,
    SHIP_GTE_DPCS = 0x4a780010,
    SHIP_GTE_RTIRTR = 0x4a498012,
    SHIP_GTE_RTPS = 0x4a180001,
    SHIP_GTE_RTPT = 0x4a280030,
    SHIP_GTE_SQR12 = 0x4aa80428,
    SHIP_GTE_SQR0 = 0x4aa00428,
    SHIP_GTE_LLV0 = 0x4a4a6012,
    SHIP_GTE_LLIR = 0x4a4be012,
    SHIP_GTE_NCLIP = 0x4b400006,
    SHIP_GTE_AVSZ3 = 0x4b58002d,
    SHIP_GTE_AVSZ4 = 0x4b68002e,
    SHIP_GTE_RTV0TR = 0x4a480012,
    SHIP_GTE_OP12 = 0x4b78000c
};

/* Load either native short/long vector scalars, truncating as MTC2 does. Never
 * reinterpret a host pointer, an SVECTOR pad word or serialized bytes as XYZ. */
#ifdef SHIP_PSX
/* COP2 encodes the slot in the instruction. Keep constant slots visible
 * even when optimizing for size, rather than calling the register switch. */
__attribute__((always_inline))
#endif
static inline void ship_gte_vector(Gte *g, unsigned slot, int32_t x, int32_t y, int32_t z)
{
    gte_write_data(g, slot * 2, (uint16_t)x | ((uint32_t)(uint16_t)y << 16));
    gte_write_data(g, slot * 2 + 1, (uint16_t)z);
}

/* A quad or two line segments. Retail uses the fourth vertex's depth and
 * flags for the entire batch, not an independent depth per segment. */
static inline void ship_gte_four(Gte *g, const int32_t first[2][3], const int32_t last[2][3],
                                 const uint32_t offset[3], uint32_t xy[4])
{
#ifdef SHIP_PSX
    ship_gte_vector(g, 0, first[0][0] + offset[0], first[0][1] + offset[1], first[0][2] + offset[2]);
    ship_gte_vector(g, 1, first[1][0] + offset[0], first[1][1] + offset[1], first[1][2] + offset[2]);
    ship_gte_vector(g, 2, last[0][0] + offset[0], last[0][1] + offset[1], last[0][2] + offset[2]);
    gte_execute(g, SHIP_GTE_RTPT);
    xy[0] = gte_read_data(g, 12);
    xy[1] = gte_read_data(g, 13);
    xy[2] = gte_read_data(g, 14);
#else
    for (unsigned i = 0; i < 3; ++i) {
        const int32_t *p = i < 2 ? first[i] : last[0];
        ship_gte_vector(g, i, p[0] + offset[0], p[1] + offset[1], p[2] + offset[2]);
    }
    gte_execute(g, SHIP_GTE_RTPT);
    for (unsigned i = 0; i < 3; ++i)
        xy[i] = gte_read_data(g, 12 + i);
#endif
    ship_gte_vector(g, 0, last[1][0] + offset[0], last[1][1] + offset[1], last[1][2] + offset[2]);
    gte_execute(g, SHIP_GTE_RTPS);
    xy[3] = gte_read_data(g, 14);
}

/* Native matrices contain scalar halfwords, not serialized LE words. GTE's
 * fifth rotation register only consumes m[2][2], never the struct padding. */
static inline uint32_t ship_matrix_rotation_word(const MATRIX *matrix, unsigned word)
{
    unsigned low = word * 2;
    uint32_t value = (uint16_t)matrix->m[low / 3][low % 3];
    if (word < 4) {
        unsigned high = low + 1;
        value |= (uint32_t)(uint16_t)matrix->m[high / 3][high % 3] << 16;
    }
    return value;
}

/* Control bases 0/8/16 select rotation/light/color; translation is independent.
 * Serialized/unaligned asset matrices must first be decoded to native scalars. */
static inline void ship_gte_matrix(Gte *g, unsigned base, const MATRIX *matrix)
{
    /* Keep both the matrix offsets and the COP2 register numbers constant. */
    gte_write_ctrl(g, base, ship_matrix_rotation_word(matrix, 0));
    gte_write_ctrl(g, base + 1, ship_matrix_rotation_word(matrix, 1));
    gte_write_ctrl(g, base + 2, ship_matrix_rotation_word(matrix, 2));
    gte_write_ctrl(g, base + 3, ship_matrix_rotation_word(matrix, 3));
    gte_write_ctrl(g, base + 4, ship_matrix_rotation_word(matrix, 4));
}

/* LDC(L)MV/STC(L)MV: only the selected column changes; no pad or adjacent
 * element is read/written, even on a host whose pointer width differs. */
static inline void ship_gte_load_column(Gte *g, const MATRIX *matrix, unsigned column)
{
    for (unsigned row = 0; row < 3; ++row)
        gte_write_data(g, 9 + row, (uint16_t)matrix->m[row][column]);
}

static inline void ship_gte_store_column(const Gte *g, MATRIX *matrix, unsigned column)
{
    for (unsigned row = 0; row < 3; ++row)
        matrix->m[row][column] = (int16_t)gte_read_data(g, 9 + row);
}

/* Shared by resident airbrake articulation and model projection. Retail
 * wraps each translation sum at 32 bits, then rotates the three columns. */
static inline void ship_gte_compose_transform(Gte *gte, const MATRIX *parent, const MATRIX *local, MATRIX *out)
{
    for (unsigned row = 0; row < 3; ++row) {
        uint32_t sum = 0;
        for (unsigned col = 0; col < 3; ++col)
            sum += (uint32_t)local->t[col] * (uint32_t)(int32_t)parent->m[row][col];
        out->t[row] = (uint32_t)parent->t[row] + ((int32_t)sum >> 12);
    }
    ship_gte_matrix(gte, 8, parent);
    for (unsigned col = 0; col < 3; ++col) {
        ship_gte_load_column(gte, local, col);
        gte_execute(gte, SHIP_GTE_LLIR);
        ship_gte_store_column(gte, out, col);
    }
}
#endif
