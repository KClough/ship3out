#ifndef SHIP_PSX_GTE_HW_H
#define SHIP_PSX_GTE_HW_H

#include <psyz/gte.h>
#include <stdint.h>

/* The address identifies the SDK binding, not a copyable register file.
 * Legacy uses one physical GTE. Independent scene replay is host-only. */
typedef struct { uint8_t identity; } Gte;
void gte_reset(Gte *g);

/* COP2 register numbers are instruction fields. Constant accesses go straight
 * to the hardware; loops use the shared dispatchers in gte.c. MFC2 and CFC2
 * have one CPU load-delay slot. */
static inline __attribute__((always_inline)) uint32_t gte_read_data(const Gte *g, unsigned index)
{
    (void)g;
    if (!__builtin_constant_p(index)) return Psyz_GteDataRead(index);
    uint32_t value;
    __asm__ volatile ("mfc2 %0,$%1\n\tnop" : "=r"(value) : "i"(index & 31));
    return value;
}

static inline __attribute__((always_inline)) uint32_t gte_read_ctrl(const Gte *g, unsigned index)
{
    (void)g;
    if (!__builtin_constant_p(index)) return Psyz_GteCtrlRead(index);
    uint32_t value;
    __asm__ volatile ("cfc2 %0,$%1\n\tnop" : "=r"(value) : "i"(index & 31));
    return value;
}

static inline __attribute__((always_inline)) void gte_write_data(Gte *g, unsigned index, uint32_t value)
{
    (void)g;
    if (!__builtin_constant_p(index)) {
        Psyz_GteDataWrite(index, value);
        return;
    }
    __asm__ volatile ("mtc2 %0,$%1" : : "r"(value), "i"(index & 31));
    /* LZCS starts a computation without a separate command. */
    if ((index & 31) == 30) __asm__ volatile ("nop\n\tnop");
}

static inline __attribute__((always_inline)) void gte_write_ctrl(Gte *g, unsigned index, uint32_t value)
{
    (void)g;
    if (!__builtin_constant_p(index)) {
        Psyz_GteCtrlWrite(index, value);
        return;
    }
    __asm__ volatile ("ctc2 %0,$%1" : : "r"(value), "i"(index & 31));
}

/* Two slots between the final input transfer and a command. Reading its
 * result interlocks with COP2, so no command-specific wait loop is needed. */
static inline __attribute__((always_inline)) void gte_execute(Gte *g, uint32_t word)
{
    (void)g;
    __asm__ volatile ("nop\n\tnop\n\t.word %0" : : "i"(word));
}

static inline unsigned gte_leading_sign(Gte *g, int32_t value)
{
    gte_write_data(g, 30, value);
    return gte_read_data(g, 31);
}

static inline int32_t gte_square_sum(Gte *g, int16_t x, int16_t y, int16_t z, unsigned shift)
{
    gte_write_data(g, 9, x);
    gte_write_data(g, 10, y);
    gte_write_data(g, 11, z);
    if (shift) gte_execute(g, 0x4aa80428);
    else gte_execute(g, 0x4aa00428);
    return (int32_t)(gte_read_data(g, 25) + gte_read_data(g, 26) + gte_read_data(g, 27));
}

/* CODE provenance is a host diagnostic. NFE consumes only the RGB bytes. */
static inline void gte_write_rgbc_undefined(Gte *g, uint32_t rgb, uint32_t origin)
{
    (void)origin;
    gte_write_data(g, 6, rgb & 0xffffffu);
}

static inline uint32_t gte_read_rgb(const Gte *g, unsigned index)
{
    return gte_read_data(g, index) & 0xffffffu;
}

#endif
