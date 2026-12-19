#include "gte_state.h"

static Gte sdk;
static Gte *bound = &sdk;

Gte *ship_psyz_gte_bind(Gte *state)
{
    Gte *previous = bound;
    bound = state;
    return previous;
}

void gte_reset(Gte *g)
{
    /* The game resets its GTE before display setup calls InitGeom. Enable
     * CU2 now, leaving the other status bits and the SDK's BIOS patch alone. */
    uint32_t status;
    __asm__ volatile ("mfc0 %0,$12\n\tnop" : "=r"(status));
    __asm__ volatile ("mtc0 %0,$12\n\tnop\n\tnop" : : "r"(status | (1u << 30)));
    *g = (Gte){0};
    for (unsigned i = 0; i < 32; ++i) {
        gte_write_ctrl(g, i, 0);
        /* Skip SXYP/IRGB aliases, RES1 and read-only ORGB/LZCR. Writing
         * zero to LZCS gives the initial LZCR value of 32. */
        if ((i < 28 && i != 15 && i != 23) || i == 30) gte_write_data(g, i, 0);
    }
}

/* Each arm names a literal COP2 register; no self-modifying code or cache
 * flushes. Keep these four switches out of the game's indexed inner loops. */
#define REGISTERS(OP) \
    OP(0)  OP(1)  OP(2)  OP(3)  OP(4)  OP(5)  OP(6)  OP(7)  \
    OP(8)  OP(9)  OP(10) OP(11) OP(12) OP(13) OP(14) OP(15) \
    OP(16) OP(17) OP(18) OP(19) OP(20) OP(21) OP(22) OP(23) \
    OP(24) OP(25) OP(26) OP(27) OP(28) OP(29) OP(30) OP(31)

unsigned int Psyz_GteDataRead(unsigned reg)
{
#define READ(n) case n: return gte_read_data(bound, n);
    switch (reg & 31) { REGISTERS(READ) }
#undef READ
    __builtin_unreachable();
}

unsigned int Psyz_GteCtrlRead(unsigned reg)
{
#define READ(n) case n: return gte_read_ctrl(bound, n);
    switch (reg & 31) { REGISTERS(READ) }
#undef READ
    __builtin_unreachable();
}

void Psyz_GteDataWrite(unsigned reg, unsigned int value)
{
#define WRITE(n) case n: gte_write_data(bound, n, value); return;
    switch (reg & 31) { REGISTERS(WRITE) }
#undef WRITE
}

void Psyz_GteCtrlWrite(unsigned reg, unsigned int value)
{
#define WRITE(n) case n: gte_write_ctrl(bound, n, value); return;
    switch (reg & 31) { REGISTERS(WRITE) }
#undef WRITE
}
