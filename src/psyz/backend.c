/* PSY-Z backend. No guest pointers or CPU state. */
#include <psyz.h>
#include "libgpu_private.h"

#include <assert.h>
#include <limits.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

extern const int16_t rsin_quarter_wave[1032];

short Psyz_GteSqrtOverflow(int index)
{
    /* Retail SQRT is immediately after the sine table. Represent that scalar
     * relationship explicitly, independent of host linker order/pointer width. */
    assert(index >= -320 && index <= -129);
    return rsin_quarter_wave[1032 + index];
}

short Psyz_GteNormalOverflow(int index)
{
    /* MSC02's table at 801790ec aliases earlier scalar objects. The only
     * reachable exceptions for three s16 components are zero, the isolated
     * sum c0000000, and sums 80000000..bfffffff. No guest-address map or
     * native out-of-bounds access is needed. Data provenance: ag3-decomp
     * 8cbb764; see src/modern/UPSTREAM_NOTICE. */
    if (index == -64) return 0x10f0; /* DPCR address literal's low halfword. */
    if (index == -320) return 0x01ee; /* ratan2_table[970], immutable scalar. */
    assert(index >= -192 && index <= -129);
    unsigned half = (unsigned)(index + 192);
    const DRAWENV *draw = &Psyz_GpuFront.draw;
    if (half < 4) {
        switch (half) {
        case 0: return draw->tpage;
        case 1: return draw->dtd | ((unsigned)draw->dfe << 8);
        case 2: return draw->isbg | ((unsigned)draw->r0 << 8);
        default: return draw->g0 | ((unsigned)draw->b0 << 8);
        }
    }
    if (half < 36) {
        unsigned word = (half - 4) / 2;
        uint32_t value;
        if (word == 0) {
            /* PutDrawEnv's cache holds a scalar end tag, never an OT link.
             * Preserve initial zero and ResetGraph's invalidation as well.
             * Do not truncate a host pointer into a pretend guest address. */
            u_long tag = getaddr(&draw->dr_env);
            assert(tag == 0 || tag == ULONG_MAX || isendprim(&draw->dr_env));
            value = (tag == 0 ? 0 : 0xffffffu) | ((uint32_t)getlen(&draw->dr_env) << 24);
        } else {
            value = draw->dr_env.code[word - 1];
        }
        return (int16_t)(value >> ((half & 1) * 16));
    }
    if (half < 46) {
        _Static_assert(sizeof(DISPENV) == 20, "scalar display-cache layout");
        int16_t value;
        memcpy(&value, (const unsigned char*)&Psyz_GpuFront.disp + (half - 36) * 2, 2);
        return value;
    }
    /* Immutable retail metadata, not host layout or the newer SDK's limits. */
    static const int16_t limits[12] = {1024, 0, 1024, 0, 1024, 0,
                                      512, 0, 512, 0, 1024, 0};
    if (half < 58) return limits[half - 46];
    static const uint16_t move_prefix[6] = {0xffff, 0x04ff, 0, 0x8000, 0, 0};
    return (int16_t)move_prefix[half - 58];
}

void psyz_log(unsigned int level, const char *file, unsigned int line,
              const char *function, const char *format, ...)
{
    static const char *const levels[] = {"debug", "info", "warning", "error"};
    fprintf(stderr, "[M] PSY-Z %s %s:%u %s: ",
            level < sizeof levels / sizeof levels[0] ? levels[level] : "unknown",
            file, line, function);
    va_list arguments;
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}
